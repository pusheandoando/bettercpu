// cli/src/value_format.cpp
#include "value_format.hpp"

#include "bettercpu/colors.hpp"

#include <cstdio>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr double kHighUsageThreshold = 80.0;
constexpr double kModerateUsageThreshold = 25.0;


std::string format_decimal(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f", value);


    return buffer;
}
}


std::string fit(std::string text, int width, char fill) {
    int visible_width = std::max(width, 0);
    text.resize(static_cast<size_t>(visible_width), fill);


    return text;
}


std::string fit_right(const std::string& text, int width, char fill) {
    if (static_cast<int>(text.size()) >= width) {
        return fit(text, width, fill);
    }

    size_t padding_width = static_cast<size_t>(width) - text.size();
    std::string padding(padding_width, fill);


    return padding + text;
}


std::string format_percent(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f%%", value);


    return buffer;
}


std::string format_memory(uint64_t kilobytes) {
    double megabytes = static_cast<double>(kilobytes) / 1024.0;

    if (megabytes >= 1024.0) {
        return format_decimal(megabytes / 1024.0) + "G";
    }


    return format_decimal(megabytes) + "M";
}


std::string format_load(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);


    return buffer;
}


std::string format_process_count(size_t count) {
    if (count == 1) {
        return "1 process";
    }


    return std::to_string(count) + " processes";
}


const char* describe_state(char state) {
    switch (state) {
        case 'R':
            return "running";
        case 'S':
            return "sleeping";
        case 'D':
            return "disk io";
        case 'I':
            return "idle";
        case 'T':
            return "stopped";
        case 't':
            return "traced";
        case 'Z':
            return "zombie";
        case 'X':
            return "dead";
        default:
            return "unknown";
    }
}


const char* usage_color(double usage_percent) {
    if (usage_percent >= kHighUsageThreshold) {
        return CLR_LRED;
    }

    if (usage_percent >= kModerateUsageThreshold) {
        return CLR_LYELLOW;
    }


    return "";
}
}