// core/include/bettercpu/memguard.hpp
#pragma once

#include "bettercpu/pressure_stall.hpp"

#include <string>
#include <vector>
#include <cstdint>
#include <sys/types.h>





namespace bettercpu {
struct MemoryPressure {
    double avg10;
    double avg60;
    double avg300;
};


struct ProcessMemoryUsage {
    pid_t pid;
    std::string comm;
    uint64_t rss_kb;
};


enum class MemoryPressureLevel {
    Healthy,
    Rising,
    Critical,
};


struct MemoryUsage {
    uint64_t total_kb;
    uint64_t available_kb;
};


class MemGuard {
public:
    MemoryPressure read_memory_pressure() const;
    MemoryPressureLevel classify(const MemoryPressure& pressure) const;
    MemoryUsage read_memory_usage() const;
    int read_swappiness() const;
    int read_vfs_cache_pressure() const;
    bool set_swappiness(int value) const;
    bool set_vfs_cache_pressure(int value) const;
    std::vector<ProcessMemoryUsage> top_memory_consumers(int limit) const;
    bool is_protected_process(const ProcessMemoryUsage& usage) const;
    bool request_graceful_termination(pid_t pid) const;

private:
    int read_oom_score_adj(pid_t pid) const;
    PressureStallInfo pressure_stall_info_;
};
}