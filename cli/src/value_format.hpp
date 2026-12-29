// cli/src/value_format.hpp
#pragma once

#include <string>
#include <cstdint>





namespace bettercpu::cli {
std::string fit(std::string text, int width, char fill=' ');
std::string fit_right(const std::string& text, int width, char fill= ' ');
std::string format_percent(double value);
std::string format_memory(uint64_t kilobytes);
const char* usage_color(double usage_percent);
std::string format_load(double value);
std::string format_process_count(size_t count);
const char* describe_state(char state);
}