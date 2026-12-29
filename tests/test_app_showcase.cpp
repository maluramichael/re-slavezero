// -showcase-record: the video of the autopilot, and that it plays the run of the tests.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "game/autopilot.h"
#include "game/autopilot_runs.h"
#include "game/controls.h"
#include "game/savegame.h"
#include "mission.h"
#include "platform.h"
#include "platform/system.h"
#include "re/test.h"

using re::test::check;

namespace {

std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// What a command prints; empty with `ok` false when it cannot be run.
std::string output_of(const std::string& command, bool& ok) {
    const std::string file = sz::exe_folder() + "showcase-probe.txt";
    std::string line = command + " > \"" + file + "\" 2>&1";
#ifdef _WIN32
    line = "\"" + line + "\"";  // cmd takes off the outer quotes
#endif
    ok = std::system(line.c_str()) == 0;
    std::string text = content(file);
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    std::remove(file.c_str());
    return text;
}

bool has_ffmpeg() {
    bool ok = false;
    output_of("ffmpeg -version", ok);
    if (!ok) std::puts("skipped: no ffmpeg in the PATH");
    return ok;
}

std::string log() {
    return content(sz::exe_folder() + "slavezero.log");
}

// The unseen game with these arguments; its exit code.
int run(const std::string& arguments) {
    int foreground = 0;
    const int code = Program(arguments).finish(foreground);
    check(foreground == 0, "never in the foreground");
    return code;
}

}  // namespace

RE_TEST(app_showcase_switches_belong_together) {
    const std::string video = "\"" + sz::exe_folder() + "showcase-refused.mp4\"";
    check(run("-showcase-nomusic") == 1, "no video without -showcase-record");
    check(run("-showcase-speed 2") == 1, "no speed without -showcase-record");
    check(run("-showcase-record " + video + " -showcase-speed 0.5") == 1, "slower than it is played makes no sense");
    check(run("-showcase-record " + video + " -camera 1,2,3,4,5") == 1, "nobody flies a camera in a video");
    check(run("-showcase-record " + video + " -autopilot 10") == 1, "the video is all autopilot already");
    check(content(sz::exe_folder() + "showcase-refused.mp4").empty(), "nothing written");
}

// The first seconds of a video are the first steps of the section that the tests play, down to the position of the
// player.
RE_TEST_DATA(app_showcase_records_the_run_of_the_tests) {
    if (!has_ffmpeg()) return;
    const std::string video = sz::exe_folder() + "showcase.mp4";
    std::remove(video.c_str());
    // The software renderer takes long for a picture of 1920x1080: ten seconds in all, minutes on a busy machine.
    const bool fast = std::string(kRenderers[0]) == "d3d9";
    const int seconds = fast ? 8 : 2;
    const int code = run("-data \"" + game_dir + "\" -renderer " + kRenderers[0] + " -level m01_a -showcase-record \"" +
                         video + "\" -showcase-seconds " + std::to_string(seconds) + " -showcase-nomusic");
    check(code == 0, "exit code " + std::to_string(code));
    check(log().find("recording ") != std::string::npos && log().find(", without music") != std::string::npos,
          "without music");

    bool ok = false;
    const std::string streams = output_of(
        "ffprobe -v error -show_entries stream=codec_name,width,height,r_frame_rate,color_space,color_primaries,"
        "color_transfer,sample_rate,channels,duration -of default=nw=1 \"" +
            video + "\"",
        ok);
    const auto has = [&](const std::string& line) { return streams.find(line + "\n") != std::string::npos; };
    check(ok && has("width=1920") && has("height=1080") && has("r_frame_rate=30/1"), "1920x1080 at 30: " + streams);
    check(has("color_space=bt709") && has("color_primaries=bt709") && has("color_transfer=bt709"), "tagged BT.709");
    check(has("codec_name=aac") && has("sample_rate=48000") && has("channels=2"), "stereo sound at 48 kHz");
    check(has("duration=" + std::to_string(seconds) + ".000000"), "as long as asked");
    const std::string volume =
        output_of("ffmpeg -hide_banner -nostats -i \"" + video + "\" -af volumedetect -f null -", ok);
    const size_t at = volume.find("mean_volume: ");
    check(at != std::string::npos && std::atof(volume.c_str() + at + 13) > -60, "effects are heard");

    // The same section without a video.
    Mission mission(game_dir, "m01_a");
    sz::start_run(mission.battle, *sz::autopilot_run("m01_a"), nullptr);
    sz::Player player = at_start(mission);
    sz::Save save(std::string("m01_a"), mission.battle.arms(), false);
    const sz::Controls controls("", true);
    sz::Autopilot pilot(controls);
    const int steps = seconds * 30;
    for (int step = 0; step < steps; ++step) {
        const sz::Pad pad = pilot.given_up() ? sz::Pad{} : pilot.step(mission.world, player, mission.battle);
        player.look(controls.yaw(pad.dx), controls.pitch(pad.dy));
        save.step(mission.world, player, mission.battle, controls.keys(pad.held));
    }
    char expected[160];
    const sz::Vec3& at_end = player.position();
    std::snprintf(expected, sizeof(expected), "%d steps, health %.0f, %zu enemies left, at %.1f %.1f %.1f", steps,
                  static_cast<double>(mission.battle.arms().health), mission.battle.alive(),
                  static_cast<double>(at_end.x), static_cast<double>(at_end.y), static_cast<double>(at_end.z));
    check(log().find(std::string("showcase m01_a: video length reached, ") + expected) != std::string::npos,
          std::string("the same run without the video: ") + expected);
    std::remove(video.c_str());
}

// Above 1x only some steps are pictures: the run comes further in the same time.
RE_TEST_DATA(app_showcase_speed_takes_every_so_many_steps) {
    if (!has_ffmpeg()) return;
    const std::string video = sz::exe_folder() + "showcase-fast.mp4";
    std::remove(video.c_str());
    const int code = run("-data \"" + game_dir + "\" -renderer " + kRenderers[0] + " -level m01_a -showcase-record \"" +
                         video + "\" -showcase-seconds 1 -showcase-speed 4");
    check(code == 0, "exit code " + std::to_string(code));
    const std::string text = log();
    const size_t at = text.rfind("showcase m01_a: video length reached, ");
    const int steps = at == std::string::npos ? 0 : std::atoi(text.c_str() + at + 38);
    // A line of the radio plays at 1x, so it is less than 120.
    check(steps > 60 && steps <= 120, "30 pictures from " + std::to_string(steps) + " steps");
    std::remove(video.c_str());
}
