// cli/src/key_hints.cpp
#include "key_hints.hpp"

#include "bettercpu/colors.hpp"

#include <algorithm>





namespace bettercpu::cli {
std::string hint_line(const std::vector<KeyHint>& hints, int columns) {
    size_t width = static_cast<size_t>(std::max(columns, 0));
    size_t visible_width = 0;
    std::string line;

    for (const auto& hint : hints) {
        std::string key = " " + std::string(hint.key) + " ";
        std::string label = " " + std::string(hint.label) + "  ";

        if (visible_width + key.size() + label.size() > width) {
            break;
        }

        visible_width += key.size() + label.size();
        line += CLR_REVERSE + key + CLR_RESET + label;
    }


    return line;
}
}