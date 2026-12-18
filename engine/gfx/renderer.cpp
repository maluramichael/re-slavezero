#include "gfx/renderer.h"

#include "re/log.h"

namespace sz {

std::unique_ptr<Renderer> make_renderer(HWND__* window, RendererKind kind) {
    if (kind != RendererKind::Gdi) {
        std::string error;
        if (auto d3d9 = make_d3d9_renderer(window, error)) return d3d9;
        re::log_line("Direct3D 9 unavailable, using GDI: %s", error.c_str());
    }
    return make_soft_renderer(window);
}

}  // namespace sz
