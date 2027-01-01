#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "gfx/renderer.h"
#include "platform/bmp.h"
#include "platform/window.h"
#include "re/test.h"
#include "scene/scene.h"

namespace {

using re::test::check;
using Clock = std::chrono::steady_clock;
constexpr int kWidth = 640, kHeight = 480;

struct View {
    const char* mission;
    int yaw;
    double draw_ms = 0;
};

struct Probe {
    sz::Window& window;
    sz::Renderer& renderer;
    sz::DrawCounts& counts;
    int warmup;
};

sz::Camera start_camera(const sz::Scene& scene, const View& view) {
    const sz::Instance* start = scene.find("player_start_1");
    if (!start) throw std::runtime_error(std::string(view.mission) + ": no start");
    const sz::Vec3 eye = {start->matrix.m[12], start->matrix.m[13], start->matrix.m[14] + 60};
    return sz::camera_at(eye, static_cast<float>(view.yaw), 0);
}

double ms_since(Clock::time_point begin) {
    return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
}

double median(const std::vector<double>& sorted) {
    return (sorted[(sorted.size() - 1) / 2] + sorted[sorted.size() / 2]) / 2;
}

double measure(Probe& probe, const sz::Scene& scene, const View& view, int frames) {
    const auto camera = start_camera(scene, view);
    std::vector<double> frame_ms, draw_ms;
    frame_ms.reserve(static_cast<size_t>(frames));
    draw_ms.reserve(static_cast<size_t>(frames));
    for (int i = -probe.warmup; i < frames; ++i) {
        probe.window.pump();
        probe.counts = {};
        const auto begin = Clock::now();
        if (!probe.renderer.begin_frame(0)) throw std::runtime_error("no frame");
        const auto drawing = Clock::now();
        scene.draw(probe.renderer, camera, kWidth, kHeight);
        const double draw = ms_since(drawing);
        probe.renderer.end_frame();
        const double frame = ms_since(begin);
        if (i < 0) continue;
        frame_ms.push_back(frame);
        draw_ms.push_back(draw);
    }
    std::sort(frame_ms.begin(), frame_ms.end());
    std::sort(draw_ms.begin(), draw_ms.end());
    const size_t p99 = (99 * frame_ms.size() + 99) / 100 - 1;
    std::printf("  %s yaw %3d, %d frames: frame %.2f / %.2f ms, draw %.2f / %.2f ms, %zu calls, %zu vertices\n",
                view.mission, view.yaw, frames, median(frame_ms), frame_ms[p99], median(draw_ms), draw_ms[p99],
                probe.counts.calls, probe.counts.vertices);
    return median(draw_ms);
}

sz::Image capture(sz::Renderer& renderer, const sz::Scene& scene, const sz::Camera& camera) {
    sz::Image image;
    if (!renderer.begin_frame(0)) throw std::runtime_error("no frame for capture");
    scene.draw(renderer, camera, kWidth, kHeight);
    renderer.end_frame(&image);
    return image;
}

void compare_captures(Probe& probe, const sz::Scene& scene, const View& view) {
    const auto camera = start_camera(scene, view);
    check(probe.counts.calls > 0 && probe.counts.vertices >= 3 * probe.counts.calls, "Direct3D draw counts");
    const auto image = capture(probe.renderer, scene, camera);
    probe.renderer.count_draws(nullptr);
    const auto plain = capture(probe.renderer, scene, camera);
    probe.renderer.count_draws(&probe.counts);
    check(image.width == plain.width && image.height == plain.height && image.pixels == plain.pixels,
          "draw counters preserve the picture");
    const std::string path = std::string("perf-") + view.mission + "-" + std::to_string(view.yaw) + ".bmp";
    check(!image.pixels.empty() &&
              sz::write_bmp({path.begin(), path.end()}, image.width, image.height, image.pixels.data()),
          "save " + path);
}

}  // namespace

RE_TEST_DATA(level_frame_times) {
    const bool benchmark = std::getenv("SLAVEZERO_BENCHMARK") != nullptr;
    sz::Window window(L"test", kWidth, kHeight);
    window.pump();
    sz::DrawCounts counts;
    std::string error;
    auto renderer = sz::make_d3d9_renderer(window.handle(), error);
    if (!renderer) {
        if (benchmark) throw std::runtime_error(error);
        renderer = sz::make_soft_renderer(window.handle());
    }
    std::printf("  renderer: %s\n", renderer->name());
    if (benchmark) renderer->count_draws(&counts);
    Probe probe{window, *renderer, counts, benchmark ? 10 : 0};
    std::vector<View> views;
    for (const char* mission : {"m01_a", "m15_a", "M07_C"}) {
        sz::Scene scene(game_dir, mission);
        scene.upload(*renderer);
        for (int yaw = 0; yaw < 360; yaw += 45) {
            View view{mission, yaw};
            view.draw_ms = measure(probe, scene, view, benchmark ? 10 : 5);
            views.push_back(view);
        }
    }
    if (!benchmark) return;
    const auto extremes = std::minmax_element(views.begin(), views.end(),
                                              [](const View& a, const View& b) { return a.draw_ms < b.draw_ms; });
    for (const auto view : {extremes.first, extremes.second}) {
        sz::Scene scene(game_dir, view->mission);
        scene.upload(*renderer);
        measure(probe, scene, *view, 200);
        compare_captures(probe, scene, *view);
    }
}
