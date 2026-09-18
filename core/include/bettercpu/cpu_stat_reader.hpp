// core/include/bettercpu/cpu_stat_reader.hpp
#pragma once

#include <string>
#include <cstdint>
#include <unordered_map>





namespace bettercpu {
struct CpuTimeFields {
    uint64_t user;
    uint64_t nice;
    uint64_t system;
    uint64_t idle;
    uint64_t iowait;
    uint64_t irq;
    uint64_t softirq;
    uint64_t steal;
};


struct CpuStatSnapshot {
    CpuTimeFields aggregate;
    bool aggregate_valid;
    std::unordered_map<int, CpuTimeFields> per_cpu;
};


class CpuStatReader {
public:
    CpuStatSnapshot read_snapshot() const;
    double delta_usage_percent(const CpuTimeFields& previous, const CpuTimeFields& current) const;
    double delta_priority_usage_percent(const CpuTimeFields& previous, const CpuTimeFields& current) const;

private:
    uint64_t total_ticks(const CpuTimeFields& fields) const;
    bool parse_cpu_line(const std::string& line, std::string& label, CpuTimeFields& fields) const;
    bool extract_cpu_index(const std::string& label, int& cpu_id) const;
};
}