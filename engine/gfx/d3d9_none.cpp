// Where there is no Direct3D the software renderer draws.
#include "gfx/renderer.h"

namespace sz {

std::unique_ptr<Renderer> make_d3d9_renderer(HWND__*, std::string& error) {
    error = "not on this system";
    return nullptr;
}

}  // namespace sz
