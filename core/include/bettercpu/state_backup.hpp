// core/include/bettercpu/state_backup.hpp
#pragma once

#include "bettercpu/governor.hpp"

#include <string>
#include <vector>
#include <cstdint>
#include <utility>
#include <optional>





namespace bettercpu {
struct SystemStateBackup {
    std::string boot_id;
    std::vector<CpuFreqState> cpu_freq_states;
    int swappiness;
    int vfs_cache_pressure;
    int dirty_ratio;
    int dirty_background_ratio;
    std::optional<bool> turbo_enabled;
    std::vector<std::pair<std::string, std::string>> io_schedulers;
    std::vector<std::pair<int, std::optional<int64_t>>> idle_resume_latencies_us;
};


class StateBackup {
public:
    explicit StateBackup(std::string backup_file_path);
    bool save(const SystemStateBackup& state) const;
    std::optional<SystemStateBackup> load() const;
    bool exists() const;
    bool remove() const;
    static std::string current_boot_id();

private:
    std::string backup_file_path_;
};
}