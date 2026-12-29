// cli/src/system_header.hpp
#pragma once

#include <array>
#include <string>
#include <vector>
#include <cstdint>





namespace bettercpu::cli {
struct SystemSummary {
    double cpu_percent;
    uint64_t used_memory_kb;
    uint64_t total_memory_kb;
    std::array<double, 3> load_average;
};


std::vector<std::string> build_system_header(const SystemSummary& summary, int columns);
}