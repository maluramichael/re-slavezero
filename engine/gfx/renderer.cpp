#include "gfx/renderer.h"

#include "re/log.h"
#include "re/perf.h"

namespace sz {

const re::perf::Image* Renderer::performance_picture() {
    if (!performance_) return nullptr;
    performance_->frame();
    return performance_->image(width_, height_);
}

std::unique_ptr<Renderer> make_renderer(HWND__* window, RendererKind kind) {
    if (kind != RendererKind::Gdi) {
        std::string error;
        if (auto d3d9 = make_d3d9_renderer(window, error)) return d3d9;
        re::log_line("Direct3D 9 unavailable, using GDI: %s", error.c_str());
    }
    return make_soft_renderer(window);
}

}  // namespace sz
