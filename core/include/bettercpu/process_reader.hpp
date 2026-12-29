// core/include/bettercpu/process_reader.hpp
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>
#include <sys/types.h>





namespace bettercpu {
struct ProcessStat {
    pid_t parent_pid;
    char state;
    bool is_kernel_thread;
    uint64_t start_ticks;
    uint64_t resident_pages;
    std::string name;
};


std::vector<pid_t> list_process_ids();
std::optional<ProcessStat> read_process_stat(pid_t pid);
std::optional<uint64_t> read_process_cpu_time_ns(pid_t pid);
std::string read_process_command(pid_t pid);
std::string read_process_owner(pid_t pid);
std::string read_process_executable(pid_t pid);
}