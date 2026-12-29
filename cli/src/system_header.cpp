// cli/src/system_header.cpp
#include "system_header.hpp"
#include "value_format.hpp"

#include "bettercpu/colors.hpp"

#include <cmath>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kLabelWidth = 8;
constexpr int kPercentWidth = 6;
constexpr int kReservedWidth = 40;
constexpr int kMinimumBarWidth = 10;
constexpr int kMaximumBarWidth = 50;





std::string usage_bar(const char* label, double percent, int columns) {
    int bar_width = std::clamp(columns - kReservedWidth, kMinimumBarWidth, kMaximumBarWidth);
    double ratio = std::clamp(percent / 100.0, 0.0, 1.0);
    int filled_width = static_cast<int>(std::lround(ratio * bar_width));
    std::string color = usage_color(percent);

    if (color.empty()) {
        color = CLR_LGREEN;
    }

    std::string line = " " CLR_BOLD;
    line += fit(label, kLabelWidth);
    line += CLR_RESET "[";
    line += color;
    line += std::string(static_cast<size_t>(filled_width), '#');
    line += CLR_RESET CLR_DIM;
    line += std::string(static_cast<size_t>(bar_width - filled_width), '.');
    line += CLR_RESET "] ";
    line += fit_right(format_percent(percent), kPercentWidth);


    return line;
}
}


std::vector<std::string> build_system_header(const SystemSummary& summary, int columns) {
    double memory_percent = 0.0;

    if (summary.total_memory_kb > 0) {
        memory_percent = static_cast<double>(summary.used_memory_kb) * 100.0 / static_cast<double>(summary.total_memory_kb);
    }

    std::string cpu_line = usage_bar("CPU", summary.cpu_percent, columns);
    std::string memory_line = usage_bar("Memory", memory_percent, columns);
    memory_line += "  " + format_memory(summary.used_memory_kb) + " of " + format_memory(summary.total_memory_kb);


    return {cpu_line, memory_line};
}
}