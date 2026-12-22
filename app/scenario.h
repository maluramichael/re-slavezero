// A scenario of the oracle (tools/oracle/scenarios, docs/oracle.md), played by the engine: the same options, keys and
// mouse in the same frames. "engine <frame>" is the frame of the original in which the engine's first step happens.
#pragma once
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

#include "platform/system.h"

namespace sz {

struct Scenario {
    struct Step {
        std::string command;
        int x = 0, y = 0;
    };
    int start = 0, quit = 0;  // frames of the original
    std::multimap<int, Step> steps;
    std::map<std::string, std::string> options;  // lines of szOptions.ini for this run
    // The state of the input, as the frames go by.
    std::set<int> held;
    std::map<int, int> taps;  // key to the frame it goes up in
    int mouse_x = 320, mouse_y = 240;

    explicit Scenario(const std::wstring& path) {
        std::ifstream file(stream_name(path));
        for (std::string line; std::getline(file, line);) {
            std::istringstream words(line);
            std::string first;
            words >> first;
            if (first == "option") {
                const size_t at = line.find('=');
                if (at != std::string::npos) options[line.substr(7, at - 7)] = line.substr(at + 1);
            } else if (first == "engine") {
                words >> start;
            } else if (!first.empty() && first[0] >= '0' && first[0] <= '9') {
                Step step;
                words >> step.command >> step.x >> step.y;
                const int frame = std::stoi(first);
                if (step.command == "quit") quit = frame;
                steps.emplace(frame, step);
            }
        }
        if (quit <= start) throw std::runtime_error("-scenario needs a file with \"engine <frame>\" and a quit step");
    }

    // szOptions.ini as this run has it.
    std::string with_options(const std::string& ini) const {
        std::istringstream in(ini);
        std::string out;
        for (std::string line; std::getline(in, line);) {
            const auto found = options.find(line.substr(0, line.find('=')));
            out += (found == options.end() ? line : found->first + "=" + found->second) + "\n";
        }
        return out;
    }

    // Takes every step up to `frame` and gives how far the mouse moved.
    void advance(int frame, int& dx, int& dy) {
        dx = dy = 0;
        for (auto tap = taps.begin(); tap != taps.end();) {
            if (frame < tap->second) {
                ++tap;
                continue;
            }
            held.erase(tap->first);
            tap = taps.erase(tap);
        }
        while (!steps.empty() && steps.begin()->first <= frame) {
            const Step step = steps.begin()->second;
            steps.erase(steps.begin());
            if (step.command == "down") {
                held.insert(step.x);
            } else if (step.command == "up") {
                held.erase(step.x);
            } else if (step.command == "key" || step.command == "click") {
                const int key = step.command == "click" ? 1 : step.x;  // 1: the left mouse button
                held.insert(key);
                taps[key] = frame + 3;  // as oracle.dll holds it
            } else if (step.command == "move") {
                dx += step.x - mouse_x;
                dy += step.y - mouse_y;
                mouse_x = step.x;
                mouse_y = step.y;
            }
        }
    }
};

}  // namespace sz
