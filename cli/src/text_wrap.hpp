// cli/src/text_wrap.hpp
#pragma once

#include <string>
#include <vector>





namespace bettercpu::cli {
std::vector<std::string> wrap_text(const std::string& text, size_t width);
}