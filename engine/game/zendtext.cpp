#include "game/zendtext.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace sz {

std::vector<std::string> end_text(const std::map<std::string, std::string>& texts, const std::string& level, bool won,
                                  size_t width) {
    const int mission = level.size() > 1 ? std::atoi(level.c_str() + 1) : 0;
    const auto text = [&](const std::string& key) {
        const auto found = texts.find("END_TEXT_" + key);
        return found == texts.end() ? std::string() : found->second;
    };
    char number[8], key[32];
    // There is no M10, the original counts on: M11 is its Mission 10. The text key keeps the number of the file.
    std::snprintf(number, sizeof(number), " %02d", mission > 10 ? mission - 1 : mission);
    std::snprintf(key, sizeof(key), "Mission%02d%sText", mission, won ? "Success" : "Fail");
    std::vector<std::string> lines = {text("Mission") + number, text(won ? "Success" : "Failed"), ""};
    std::istringstream words(text(key));
    std::string line, next;
    while (words >> next) {
        if (!line.empty() && line.size() + 1 + next.size() > width) {
            lines.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + next;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

}  // namespace sz
