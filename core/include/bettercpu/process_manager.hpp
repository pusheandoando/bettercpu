// core/include/bettercpu/process_manager.hpp
#pragma once

#include <chrono>
#include <string>
#include <vector>
#include <cstdint>
#include <optional>
#include <sys/types.h>
#include <unordered_map>





namespace bettercpu {
struct ProcessSample {
    pid_t pid;
    pid_t parent_pid;
    std::string name;
    std::string command;
    std::string user;
    char state;
    bool is_kernel_thread;
    uint64_t start_ticks;
    uint64_t resident_kb;
    double cpu_percent;
};


class ProcessManager {
public:
    // CPU usage is measured against the previous call, so the first call reports zero for every process
    std::vector<ProcessSample> collect_processes();

    
private:
    struct History {
        uint64_t start_ticks;
        std::optional<uint64_t> cpu_time_ns;
        std::string command;
        std::string user;
    };

    std::unordered_map<pid_t, History> history_;
    std::chrono::steady_clock::time_point previous_sample_time_;
};
}