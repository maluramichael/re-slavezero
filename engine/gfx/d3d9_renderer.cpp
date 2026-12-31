// d3d9.dll is loaded at run time, so the program also starts where DirectX 9 is missing.
#include <windows.h>

#include <d3d9.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "gfx/gamma_shader.h"
#include "gfx/renderer.h"
#include "re/log.h"
#include "re/perf.h"

namespace sz {
namespace {

struct Release {
    void operator()(IUnknown* p) const { p->Release(); }
};
template <class T>
using Com = std::unique_ptr<T, Release>;

struct Point {
    float x, y, z, rhw;
    DWORD color;
    float u, v, lu, lv;
};
constexpr DWORD kPointFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX2;

std::string failed(const char* what, HRESULT result) {
    char text[96];
    std::snprintf(text, sizeof(text), "%s failed (0x%08lx)", what, static_cast<unsigned long>(result));
    return text;
}

class D3d9Renderer : public Renderer {
public:
    explicit D3d9Renderer(HWND window) : window_(window) {}
    ~D3d9Renderer() override {
        textures_.clear();
        slopes_.clear();
        overlay_.reset();
        meter_.reset();
        ramp_.reset();
        copy_.reset();
        gamma_shader_.reset();
        device_.reset();
        d3d_.reset();
        if (library_) FreeLibrary(library_);
    }

    bool create(std::string& error) {
        library_ = LoadLibraryW(L"d3d9.dll");
        if (!library_) return error = "d3d9.dll is missing", false;
        using Create = IDirect3D9*(WINAPI*)(UINT);
        const auto create = reinterpret_cast<Create>(GetProcAddress(library_, "Direct3DCreate9"));
        d3d_.reset(create ? create(D3D_SDK_VERSION) : nullptr);
        if (!d3d_) return error = "Direct3DCreate9 failed", false;
        RECT client = {};
        GetClientRect(window_, &client);
        parameters_.Windowed = TRUE;
        parameters_.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameters_.BackBufferFormat = D3DFMT_UNKNOWN;  // the desktop format
        parameters_.BackBufferWidth = client.right > 0 ? client.right : 1;
        parameters_.BackBufferHeight = client.bottom > 0 ? client.bottom : 1;
        parameters_.hDeviceWindow = window_;
        parameters_.EnableAutoDepthStencil = TRUE;
        parameters_.AutoDepthStencilFormat = D3DFMT_D24X8;
        parameters_.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
        // Hardware vertex processing although the triangles come transformed: with software processing a large level
        // took 35 ms a frame in DrawPrimitiveUP instead of 9. Cards without it get software processing.
        // FPU_PRESERVE: without it Direct3D drops all double arithmetic to single precision.
        IDirect3DDevice9* device = nullptr;
        HRESULT result = E_FAIL;
        for (const DWORD processing : {D3DCREATE_HARDWARE_VERTEXPROCESSING, D3DCREATE_SOFTWARE_VERTEXPROCESSING}) {
            result = d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window_,
                                        processing | D3DCREATE_FPU_PRESERVE, &parameters_, &device);
            if (SUCCEEDED(result)) break;
        }
        if (FAILED(result)) return error = failed("CreateDevice", result), false;
        device_.reset(device);
        D3DCAPS9 caps = {};
        bumps_possible_ = SUCCEEDED(device_->GetDeviceCaps(&caps)) && (caps.TextureOpCaps & D3DTEXOPCAPS_BUMPENVMAP) &&
                          caps.MaxTextureBlendStages >= 3 && caps.MaxSimultaneousTextures >= 3;
        return true;
    }

    const char* name() const override { return "d3d9"; }

    void gamma(float value) override {
        ramp_.reset();
        if (value == 1.0f) return;
        IDirect3DPixelShader9* shader = nullptr;
        if (!gamma_shader_ && SUCCEEDED(device_->CreatePixelShader(kGammaShader, &shader))) gamma_shader_.reset(shader);
        ramp_ = texture(256, 1, 1);
        if (!gamma_shader_ || !ramp_) {
            re::log_line("gamma not applied: Direct3D 9 has no pixel shader 2.0");
            ramp_.reset();
            return;
        }
        const auto table = gamma_ramp(value);
        uint32_t pixels[256];
        for (int i = 0; i < 256; ++i) pixels[i] = 0xFF000000u | table[i] * 0x010101u;
        fill(ramp_.get(), 0, 256, 1, pixels, 0);
    }

    bool begin_frame(uint32_t clear) override {
        RECT client = {};
        GetClientRect(window_, &client);
        if (client.right <= 0 || client.bottom <= 0) return false;
        const HRESULT state = device_->TestCooperativeLevel();
        if (state == D3DERR_DEVICELOST) return false;
        // A fitted frame has its own size however large the window is; Present stretches it (COPY allows a target).
        size_frame(client.right, client.bottom, lines_);
        const UINT width = width_, height = height_;
        const D3DSWAPEFFECT effect = fit_width_ ? D3DSWAPEFFECT_COPY : D3DSWAPEFFECT_DISCARD;
        if (state == D3DERR_DEVICENOTRESET || width != parameters_.BackBufferWidth ||
            height != parameters_.BackBufferHeight || effect != parameters_.SwapEffect) {
            copy_.reset();  // the only default pool resource: a reset fails while it is held
            parameters_.BackBufferWidth = width;
            parameters_.BackBufferHeight = height;
            parameters_.SwapEffect = effect;
            if (FAILED(device_->Reset(&parameters_))) return false;
        }
        device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear, 1.0f, 0);
        if (FAILED(device_->BeginScene())) return false;
        // Reset() restores the defaults, so the state is set every frame.
        device_->SetRenderState(D3DRS_LIGHTING, FALSE);
        device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device_->SetRenderState(D3DRS_DITHERENABLE, FALSE);
        device_->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        for (DWORD stage = 0; stage < 3; ++stage) {
            const DWORD address = stage == 0 ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
            device_->SetSamplerState(stage, D3DSAMP_ADDRESSU, address);
            device_->SetSamplerState(stage, D3DSAMP_ADDRESSV, address);
            device_->SetTextureStageState(stage, D3DTSS_TEXCOORDINDEX, stage);
        }
        device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device_->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device_->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
        device_->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
        // The third stage is the shine of bump mapping, read where the slopes of the second push it.
        device_->SetTextureStageState(2, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device_->SetTextureStageState(2, D3DTSS_COLORARG2, D3DTA_CURRENT);
        device_->SetTextureStageState(2, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
        device_->SetTextureStageState(2, D3DTSS_TEXCOORDINDEX, 1);
        constexpr DWORD kOne = 0x3F800000;  // the bits of 1.0f
        device_->SetTextureStageState(1, D3DTSS_BUMPENVMAT00, kOne);
        device_->SetTextureStageState(1, D3DTSS_BUMPENVMAT01, 0);
        device_->SetTextureStageState(1, D3DTSS_BUMPENVMAT10, 0);
        device_->SetTextureStageState(1, D3DTSS_BUMPENVMAT11, kOne);
        device_->SetFVF(kPointFormat);
        return true;
    }

    void draw(const Triangle* triangles, size_t count) override {
        flush();
        std::vector<Point> points;
        points.reserve(count * 3);
        for (size_t i = 0; i < count; ++i)
            for (int k = 0; k < 3; ++k)
                // Direct3D 9 samples at whole coordinates, the interface at pixel centres: shift by half a pixel.
                points.push_back({snap16(triangles[i].x[k]) - 0.5f, snap16(triangles[i].y[k]) - 0.5f, 0.0f, 1.0f,
                                  triangles[i].color, 0, 0, 0, 0});
        if (!count) return;
        state(nullptr, nullptr, Blend::Opaque, Depth::Off, D3DTEXF_POINT);
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
        submit(D3DPT_TRIANGLELIST, static_cast<UINT>(count), points.data(), points.size());
    }

    int add_texture(int width, int height, const uint32_t* pixels, int levels) override {
        textures_.push_back(texture(width, height, levels));
        for (int i = 0; i < levels; ++i) {
            fill(textures_.back().get(), i, width, height, pixels, 0);
            pixels += static_cast<size_t>(width) * height;
            width = std::max(1, width / 2);
            height = std::max(1, height / 2);
        }
        return static_cast<int>(textures_.size()) - 1;
    }

    int add_slopes(int width, int height, const int8_t* pairs, int levels) override {
        IDirect3DTexture9* raw = nullptr;
        if (!bumps_possible_ ||
            FAILED(device_->CreateTexture(width, height, levels, 0, D3DFMT_V8U8, D3DPOOL_MANAGED, &raw, nullptr)))
            return -1;
        slopes_.emplace_back(raw);
        for (int i = 0; i < levels; ++i) {
            D3DLOCKED_RECT locked = {};
            if (FAILED(raw->LockRect(i, &locked, nullptr, 0))) break;
            const size_t line = static_cast<size_t>(width) * 2;
            for (int row = 0; row < height; ++row)
                std::memcpy(static_cast<uint8_t*>(locked.pBits) + row * locked.Pitch, pairs + row * line, line);
            raw->UnlockRect(i);
            pairs += height * line;
            width = std::max(1, width / 2);
            height = std::max(1, height / 2);
        }
        return static_cast<int>(slopes_.size()) - 1;
    }

    void drop_textures() override {
        for (DWORD stage = 0; stage < 3; ++stage) device_->SetTexture(stage, nullptr);
        slopes_.clear();
        textures_.clear();
        batch_.clear();
    }

    // Polygons that share their state are collected: one call for each costs far more than the drawing itself.
    void polygon(const Vertex* vertices, int count, const Surface& surface) override {
        if (count < 3) return;
        Point points[kMaxCorners];
        count = std::min(count, kMaxCorners);
        const DWORD alpha = static_cast<DWORD>(surface.alpha) << 24;
        for (int i = 0; i < count; ++i) {
            const Vertex& v = vertices[i];
            const DWORD color = alpha | corner_shade(surface.shade, v.add);
            points[i] = {snap16(v.x) - 0.5f, snap16(v.y) - 0.5f, 1.0f - v.depth, v.depth, color, v.u, v.v, v.lu, v.lv};
        }
        if (surface.texture != batched_.texture || surface.light != batched_.light || surface.blend != batched_.blend ||
            surface.depth != batched_.depth || surface.slopes != batched_.slopes || surface.shine != batched_.shine ||
            batch_.size() >= kMaxBatch)
            flush();
        batched_ = surface;
        for (int i = 2; i < count; ++i) batch_.insert(batch_.end(), {points[0], points[i - 1], points[i]});
    }

    // A texture drawn over the frame: the alpha of its texels is the share of the frame that stays.
    void picture(const Image& image) override {
        flush();
        int width = 1, height = 1;
        while (width < image.width) width *= 2;
        while (height < image.height) height *= 2;
        if (!overlay_ || width != overlay_width_ || height != overlay_height_) {
            device_->SetTexture(0, nullptr);
            overlay_ = texture(width, height, 1);
            overlay_width_ = width;
            overlay_height_ = height;
        }
        if (!overlay_) return;
        fill(overlay_.get(), 0, image.width, image.height, image.pixels.data(), image.width);
        const bool stretched = scale_x() != 1.0f || scale_y() != 1.0f;
        if (stretched) pad(overlay_.get(), image.width, image.height);
        const float w = static_cast<float>(image.width) * scale_x(), h = static_cast<float>(image.height) * scale_y();
        const float u = static_cast<float>(image.width) / static_cast<float>(width);
        const float v = static_cast<float>(image.height) / static_cast<float>(height);
        const float x0 = picture_left(image.width) - 0.5f;
        const Point points[4] = {{x0, -0.5f, 0, 1, 0xFFFFFFFF, 0, 0, 0, 0},
                                 {x0 + w, -0.5f, 0, 1, 0xFFFFFFFF, u, 0, 0, 0},
                                 {x0 + w, h - 0.5f, 0, 1, 0xFFFFFFFF, u, v, 0, 0},
                                 {x0, h - 0.5f, 0, 1, 0xFFFFFFFF, 0, v, 0, 0}};
        state(overlay_.get(), nullptr, Blend::Alpha, Depth::Off, stretched ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCALPHA);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        submit(D3DPT_TRIANGLEFAN, 2, points, 4);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }

    void end_frame(Image* capture) override {
        flush();
        if (ramp_) apply_gamma();
        device_->EndScene();
        if (capture) read_back(*capture);  // before Present: afterwards the back buffer is undefined
        draw_performance();                // after the capture: not part of the picture
        RECT client = {};
        GetClientRect(window_, &client);
        const Rect to = shown_rect(client.right, client.bottom);
        const RECT target = {to.x, to.y, to.x + to.width, to.y + to.height};
        device_->Present(nullptr, fit_width_ ? &target : nullptr, nullptr, nullptr);
    }

private:
    static constexpr int kMaxCorners = 64;
    static constexpr size_t kMaxBatch = 3 * 20000;  // points; old cards take no more than 65535 triangles a call

    void submit(D3DPRIMITIVETYPE kind, UINT primitives, const Point* points, size_t vertices) {
        device_->DrawPrimitiveUP(kind, primitives, points, sizeof(Point));
        if (draw_counts_) {
            ++draw_counts_->calls;
            draw_counts_->vertices += vertices;
        }
    }

    void draw_performance() {
        const re::perf::Image* meter = performance_picture();
        if (!meter) return;
        int width = 1, height = 1;
        while (width < meter->width) width *= 2;
        while (height < meter->height) height *= 2;
        if (!meter_ || meter_revision_ != meter->revision) {
            device_->SetTexture(0, nullptr);
            meter_ = texture(width, height, 1);
            fill(meter_.get(), 0, meter->width, meter->height, meter->pixels, 0);
            meter_revision_ = meter->revision;
        }
        if (!meter_ || FAILED(device_->BeginScene())) return;
        const float x0 = static_cast<float>(meter->x) - 0.5f, y0 = static_cast<float>(meter->y) - 0.5f;
        const float x1 = x0 + static_cast<float>(meter->width * meter->scale);
        const float y1 = y0 + static_cast<float>(meter->height * meter->scale);
        const float u = static_cast<float>(meter->width) / static_cast<float>(width);
        const float v = static_cast<float>(meter->height) / static_cast<float>(height);
        const Point points[4] = {{x0, y0, 0, 1, 0xFFFFFFFF, 0, 0, 0, 0},
                                 {x1, y0, 0, 1, 0xFFFFFFFF, u, 0, 0, 0},
                                 {x1, y1, 0, 1, 0xFFFFFFFF, u, v, 0, 0},
                                 {x0, y1, 0, 1, 0xFFFFFFFF, 0, v, 0, 0}};
        state(meter_.get(), nullptr, Blend::Alpha, Depth::Off, D3DTEXF_POINT);
        submit(D3DPT_TRIANGLEFAN, 2, points, 4);
        device_->EndScene();
    }

    void flush() {
        if (batch_.empty()) return;
        state(textures_[batched_.texture].get(), batched_.light >= 0 ? textures_[batched_.light].get() : nullptr,
              batched_.blend, batched_.depth, D3DTEXF_LINEAR);
        if (batched_.slopes >= 0) bump_state(slopes_[batched_.slopes].get(), textures_[batched_.shine].get());
        submit(D3DPT_TRIANGLELIST, static_cast<UINT>(batch_.size() / 3), batch_.data(), batch_.size());
        batch_.clear();
    }

    Com<IDirect3DTexture9> texture(int width, int height, int levels) {
        IDirect3DTexture9* raw = nullptr;
        // Managed: survives a device reset.
        if (FAILED(device_->CreateTexture(width, height, levels, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &raw, nullptr)))
            return nullptr;
        return Com<IDirect3DTexture9>(raw);
    }

    static void fill(IDirect3DTexture9* to, int level, int width, int height, const uint32_t* pixels, int stride) {
        D3DLOCKED_RECT locked = {};
        if (!to || FAILED(to->LockRect(level, &locked, nullptr, 0))) return;
        for (int row = 0; row < height; ++row)
            std::memcpy(static_cast<uint8_t*>(locked.pBits) + row * locked.Pitch,
                        pixels + static_cast<size_t>(row) * (stride ? stride : width), static_cast<size_t>(width) * 4);
        to->UnlockRect(level);
    }

    // The texels right of and below a picture in a larger texture repeat its edge: bilinear filtering reaches them.
    static void pad(IDirect3DTexture9* to, int width, int height) {
        D3DSURFACE_DESC desc = {};
        D3DLOCKED_RECT locked = {};
        if (FAILED(to->GetLevelDesc(0, &desc)) || FAILED(to->LockRect(0, &locked, nullptr, 0))) return;
        const auto row = [&](int y) {
            return reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(locked.pBits) + y * locked.Pitch);
        };
        const bool wider = static_cast<UINT>(width) < desc.Width;
        if (wider)
            for (int y = 0; y < height; ++y) row(y)[width] = row(y)[width - 1];
        if (static_cast<UINT>(height) < desc.Height)
            std::memcpy(row(height), row(height - 1), static_cast<size_t>(width + wider) * 4);
        to->UnlockRect(0);
    }

    void state(IDirect3DTexture9* first, IDirect3DTexture9* light, Blend blend, Depth depth,
               D3DTEXTUREFILTERTYPE filter) {
        device_->SetTexture(0, first);
        device_->SetTexture(1, light);
        device_->SetTexture(2, nullptr);
        for (DWORD stage = 0; stage < 3; ++stage) {
            device_->SetSamplerState(stage, D3DSAMP_MAGFILTER, filter);
            device_->SetSamplerState(stage, D3DSAMP_MINFILTER, filter);
            // The nearest level, as the original without its trilinear option.
            device_->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
        }
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        device_->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device_->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
        device_->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
        device_->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_TEXTURE);
        device_->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
        device_->SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        device_->SetTextureStageState(1, D3DTSS_COLOROP, light ? D3DTOP_MODULATE : D3DTOP_DISABLE);
        device_->SetTextureStageState(1, D3DTSS_ALPHAOP, light ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE);
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, blend != Blend::Opaque);
        device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device_->SetRenderState(D3DRS_ZENABLE, depth == Depth::Off ? D3DZB_FALSE : D3DZB_TRUE);
        device_->SetRenderState(D3DRS_ZWRITEENABLE, depth == Depth::TestAndWrite);
    }

    // After state(): bump mapping as d3d.dll sets it up for cards that can do it (0x100044d0, its style 1).
    void bump_state(IDirect3DTexture9* slopes, IDirect3DTexture9* shine) {
        device_->SetTexture(1, slopes);
        device_->SetTexture(2, shine);
        device_->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device_->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
        device_->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device_->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
        device_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_BUMPENVMAP);
        device_->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device_->SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    }

    // Copies the finished frame into a texture and draws it back through the ramp. Inside the scene.
    void apply_gamma() {
        IDirect3DSurface9* raw = nullptr;
        if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &raw))) return;
        const Com<IDirect3DSurface9> back(raw);
        D3DSURFACE_DESC desc = {};
        back->GetDesc(&desc);
        if (!copy_) {
            IDirect3DTexture9* made = nullptr;
            if (FAILED(device_->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format,
                                              D3DPOOL_DEFAULT, &made, nullptr)))
                return;
            copy_.reset(made);
        }
        if (FAILED(copy_->GetSurfaceLevel(0, &raw))) return;
        const Com<IDirect3DSurface9> copy(raw);
        if (FAILED(device_->StretchRect(back.get(), nullptr, copy.get(), nullptr, D3DTEXF_POINT))) return;
        state(copy_.get(), ramp_.get(), Blend::Opaque, Depth::Off, D3DTEXF_POINT);
        const float w = static_cast<float>(desc.Width) - 0.5f, h = static_cast<float>(desc.Height) - 0.5f;
        const Point points[4] = {{-0.5f, -0.5f, 0, 1, 0, 0, 0, 0, 0},
                                 {w, -0.5f, 0, 1, 0, 1, 0, 0, 0},
                                 {w, h, 0, 1, 0, 1, 1, 0, 0},
                                 {-0.5f, h, 0, 1, 0, 0, 1, 0, 0}};
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device_->SetPixelShader(gamma_shader_.get());
        submit(D3DPT_TRIANGLEFAN, 2, points, 4);
        device_->SetPixelShader(nullptr);
        device_->SetTexture(0, nullptr);
    }

    // Leaves `out` empty when the frame cannot be read.
    void read_back(Image& out) {
        out = Image{};
        IDirect3DSurface9* raw = nullptr;
        if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &raw))) return;
        const Com<IDirect3DSurface9> back(raw);
        D3DSURFACE_DESC desc = {};
        back->GetDesc(&desc);
        const bool wide = desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8;
        if (!wide && desc.Format != D3DFMT_R5G6B5) return;
        if (FAILED(device_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &raw,
                                                        nullptr)))
            return;
        const Com<IDirect3DSurface9> copy(raw);
        D3DLOCKED_RECT locked = {};
        if (FAILED(device_->GetRenderTargetData(back.get(), copy.get())) ||
            FAILED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
            return;
        out.width = static_cast<int>(desc.Width);
        out.height = static_cast<int>(desc.Height);
        out.pixels.resize(static_cast<size_t>(desc.Width) * desc.Height);
        for (UINT row = 0; row < desc.Height; ++row) {
            const uint8_t* line = static_cast<const uint8_t*>(locked.pBits) + row * locked.Pitch;
            uint32_t* to = &out.pixels[static_cast<size_t>(row) * desc.Width];
            for (UINT col = 0; col < desc.Width; ++col) {
                if (wide) {
                    uint32_t pixel;
                    std::memcpy(&pixel, line + col * 4, 4);
                    to[col] = pixel & 0xFFFFFF;
                } else {
                    uint16_t pixel;
                    std::memcpy(&pixel, line + col * 2, 2);
                    const uint32_t r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
                    to[col] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
                }
            }
        }
        copy->UnlockRect();
    }

    HWND window_;
    HMODULE library_ = nullptr;
    Com<IDirect3D9> d3d_;
    Com<IDirect3DDevice9> device_;
    D3DPRESENT_PARAMETERS parameters_ = {};
    std::vector<Com<IDirect3DTexture9>> textures_, slopes_;
    bool bumps_possible_ = false;
    std::vector<Point> batch_;
    Surface batched_;
    Com<IDirect3DTexture9> overlay_;
    Com<IDirect3DTexture9> meter_;  // the performance display
    uint32_t meter_revision_ = 0;
    Com<IDirect3DTexture9> ramp_, copy_;  // gamma(): the table, and the frame on its way through it
    Com<IDirect3DPixelShader9> gamma_shader_;
    int overlay_width_ = 0, overlay_height_ = 0;
};

}  // namespace

std::unique_ptr<Renderer> make_d3d9_renderer(HWND__* window, std::string& error) {
    auto renderer = std::make_unique<D3d9Renderer>(window);
    if (!renderer->create(error)) return nullptr;
    return renderer;
}

}  // namespace sz
