// core/src/string_utils.cpp
#include "bettercpu/string_utils.hpp"

#include <cctype>





namespace bettercpu {
std::string to_lowercase(std::string text) {
    for (char& character : text) {
        unsigned char value = static_cast<unsigned char>(character);
        int lowered_value = std::tolower(value);
        character = static_cast<char>(lowered_value);
    }


    return text;
}


std::string trim(const std::string& text) {
    constexpr const char* kWhitespace = " \t\r\n";
    size_t first = text.find_first_not_of(kWhitespace);

    if (first == std::string::npos) {
        return "";
    }

    size_t last = text.find_last_not_of(kWhitespace);


    return text.substr(first, last - first + 1);
}
}