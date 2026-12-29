// cli/src/key_hints.hpp
#pragma once

#include <string>
#include <vector>





namespace bettercpu::cli {
struct KeyHint {
    const char* key;
    const char* label;
};


std::string hint_line(const std::vector<KeyHint>& hints, int columns);
}