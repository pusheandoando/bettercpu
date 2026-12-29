// cli/src/text_wrap.cpp
#include "text_wrap.hpp"

#include <algorithm>





namespace bettercpu::cli {
std::vector<std::string> wrap_text(const std::string& text, size_t width) {
    size_t line_width = std::max<size_t>(width, 1);
    std::vector<std::string> lines;
    size_t start = 0;

    while (text.size() - start > line_width) {
        size_t break_position = text.rfind(' ', start + line_width);

        if (break_position == std::string::npos || break_position <= start) {
            lines.push_back(text.substr(start, line_width));
            start += line_width;
        } else {
            lines.push_back(text.substr(start, break_position - start));
            start = break_position + 1;
        }
    }

    lines.push_back(text.substr(start));


    return lines;
}
}