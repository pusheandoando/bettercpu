// core/src/process_manager.cpp
#include "bettercpu/process_manager.hpp"
#include "bettercpu/process_reader.hpp"

#include <utility>
#include <unistd.h>





namespace bettercpu {
namespace {
constexpr double kNanosecondsPerSecond = 1000000000.0;


double compute_cpu_percent(const std::optional<uint64_t>& previous_ns, const std::optional<uint64_t>& current_ns,
    double elapsed_seconds) {
    if (!previous_ns.has_value() || !current_ns.has_value()) {
        return 0.0;
    }

    if (*current_ns < *previous_ns || elapsed_seconds <= 0.0) {
        return 0.0;
    }

    double busy_seconds = static_cast<double>(*current_ns - *previous_ns) / kNanosecondsPerSecond;


    return busy_seconds / elapsed_seconds * 100.0;
}
}


std::vector<ProcessSample> ProcessManager::collect_processes() {
    long page_size_bytes = sysconf(_SC_PAGESIZE);
    const uint64_t page_size_kb = static_cast<uint64_t>(page_size_bytes) / 1024;
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::chrono::duration<double> elapsed = now - previous_sample_time_;
    double elapsed_seconds = elapsed.count();

    std::vector<ProcessSample> processes;
    std::unordered_map<pid_t, History> current_history;

    for (pid_t pid : list_process_ids()) {
        std::optional<ProcessStat> stat = read_process_stat(pid);

        if (!stat.has_value()) {
            continue;
        }

        ProcessSample sample{};
        History history{};
        auto previous = history_.find(pid);
        bool is_same_process = previous != history_.end() && previous->second.start_ticks == stat->start_ticks;

        if (is_same_process) {
            history = previous->second;
        } else {
            history.command = read_process_command(pid);
            history.user = read_process_owner(pid);
        }

        // The ticks in /proc/pid/stat advance in 10 ms steps, too coarse to back two decimals over one refresh
        std::optional<uint64_t> cpu_time_ns = read_process_cpu_time_ns(pid);
        sample.cpu_percent = compute_cpu_percent(history.cpu_time_ns, cpu_time_ns, elapsed_seconds);

        history.start_ticks = stat->start_ticks;
        history.cpu_time_ns = cpu_time_ns;

        sample.pid = pid;
        sample.parent_pid = stat->parent_pid;
        sample.name = stat->name;
        sample.command = history.command;
        sample.user = history.user;
        sample.state = stat->state;
        sample.is_kernel_thread = stat->is_kernel_thread;
        sample.start_ticks = stat->start_ticks;
        sample.resident_kb = stat->resident_pages * page_size_kb;

        if (sample.command.empty()) {
            sample.command = "[" + sample.name + "]";
        }

        processes.push_back(std::move(sample));
        current_history.emplace(pid, std::move(history));
    }

    history_ = std::move(current_history);
    previous_sample_time_ = now;


    return processes;
}
}