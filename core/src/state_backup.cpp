// core/src/state_backup.cpp
#include "bettercpu/state_backup.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <exception>





namespace bettercpu {
namespace {
constexpr const char* kBackupFormatHeader = "bettercpu_state_v2";
constexpr const char* kAbsentToken = "none";


std::string optional_token(const std::optional<std::string>& value) {
    if (!value.has_value() || value.value().empty()) {
        return kAbsentToken;
    }


    return value.value();
}


std::string turbo_token(const std::optional<bool>& turbo_enabled) {
    if (!turbo_enabled.has_value()) {
        return kAbsentToken;
    }


    if (turbo_enabled.value()) {
        return "on";
    }


    return "off";
}


std::string text_token(const std::string& value) {
    if (value.empty()) {
        return kAbsentToken;
    }


    return value;
}


template <typename Number> std::string number_token(const std::optional<Number>& value) {
    if (!value.has_value()) {
        return kAbsentToken;
    }


    return std::to_string(value.value());
}

bool read_cpu_states(std::istream& file, SystemStateBackup& state) {
    size_t cpu_state_count = 0;
    file >> cpu_state_count;

    for (size_t index = 0; index < cpu_state_count; index++) {
        CpuFreqState cpu_state{};
        std::string governor_token;
        std::string epp_token;
        std::string bias_token;
        file >> cpu_state.cpu_id >> governor_token >> cpu_state.min_freq_khz >> cpu_state.max_freq_khz >> epp_token >> bias_token;

        if (file.fail()) {
            return false;
        }

        if (governor_token != kAbsentToken) {
            cpu_state.governor = governor_token;
        }

        if (epp_token != kAbsentToken) {
            cpu_state.epp_value = epp_token;
        }

        if (bias_token != kAbsentToken) {
            try {
                cpu_state.energy_perf_bias = std::stoi(bias_token);
            } catch (const std::exception&) {
                cpu_state.energy_perf_bias = std::nullopt;
            }
        }

        state.cpu_freq_states.push_back(cpu_state);
    }


    return true;
}


bool read_io_schedulers(std::istream& file, SystemStateBackup& state) {
    size_t io_scheduler_count = 0;
    file >> io_scheduler_count;

    for (size_t index = 0; index < io_scheduler_count; index++) {
        std::string device_name;
        std::string scheduler_name;
        file >> device_name >> scheduler_name;

        if (file.fail()) {
            return false;
        }

        if (scheduler_name == kAbsentToken) {
            scheduler_name.clear();
        }

        state.io_schedulers.emplace_back(device_name, scheduler_name);
    }


    return true;
}


bool read_idle_latencies(std::istream& file, SystemStateBackup& state) {
    size_t idle_latency_count = 0;
    file >> idle_latency_count;

    for (size_t index = 0; index < idle_latency_count; index++) {
        int cpu_id = 0;
        std::string latency_token;
        file >> cpu_id >> latency_token;

        if (file.fail()) {
            return false;
        }

        if (latency_token == kAbsentToken) {
            state.idle_resume_latencies_us.emplace_back(cpu_id, std::nullopt);
            continue;
        }

        try {
            int64_t latency_us = std::stoll(latency_token);
            state.idle_resume_latencies_us.emplace_back(cpu_id, latency_us);
        } catch (const std::exception&) {
            state.idle_resume_latencies_us.emplace_back(cpu_id, std::nullopt);
        }
    }


    return true;
}
}





StateBackup::StateBackup(std::string backup_file_path): backup_file_path_(std::move(backup_file_path)) {}





bool StateBackup::save(const SystemStateBackup& state) const {
    std::ofstream file(backup_file_path_);

    if (!file.is_open()) {
        return false;
    }

    file << kBackupFormatHeader << "\n";
    file << state.swappiness << " "
        << state.vfs_cache_pressure << " "
        << state.dirty_ratio << " "
        << state.dirty_background_ratio << "\n";
    file << turbo_token(state.turbo_enabled) << "\n";
    file << state.cpu_freq_states.size() << "\n";

    for (const auto& cpu_state : state.cpu_freq_states) {
        file << cpu_state.cpu_id << " "
            << text_token(cpu_state.governor) << " "
            << cpu_state.min_freq_khz << " "
            << cpu_state.max_freq_khz << " "
            << optional_token(cpu_state.epp_value) << " "
            << number_token(cpu_state.energy_perf_bias)
            << "\n";
    }

    file << state.io_schedulers.size() << "\n";

    for (const auto& scheduler_entry : state.io_schedulers) {
        file << scheduler_entry.first << " "
            << text_token(scheduler_entry.second)
            << "\n";
    }

    file << state.idle_resume_latencies_us.size() << "\n";

    for (const auto& idle_entry : state.idle_resume_latencies_us) {
        file << idle_entry.first << " "
            << number_token(idle_entry.second)
            << "\n";
    }

    file << current_boot_id() << "\n";


    return file.good();
}


std::string StateBackup::current_boot_id() {
    std::ifstream file("/proc/sys/kernel/random/boot_id");
    std::string boot_id;
    file >> boot_id;


    return boot_id;
}


std::optional<SystemStateBackup> StateBackup::load() const {
    std::ifstream file(backup_file_path_);

    if (!file.is_open()) {
        return std::nullopt;
    }

    std::string header;
    file >> header;

    if (header != kBackupFormatHeader) {
        return std::nullopt;
    }

    SystemStateBackup state{};
    file >> state.swappiness >> state.vfs_cache_pressure >> state.dirty_ratio >> state.dirty_background_ratio;

    std::string turbo_state_token;
    file >> turbo_state_token;

    if (turbo_state_token == "on") {
        state.turbo_enabled = true;
    } else if (turbo_state_token == "off") {
        state.turbo_enabled = false;
    }

    if (!read_cpu_states(file, state)) {
        return std::nullopt;
    }

    if (!read_io_schedulers(file, state)) {
        return std::nullopt;
    }

    if (!read_idle_latencies(file, state)) {
        return std::nullopt;
    }

    // Backups written before 1.0.3 end here and leave the boot id empty
    file >> state.boot_id;


    return state;
}


bool StateBackup::exists() const {
    std::ifstream file(backup_file_path_);


    return file.good();
}


bool StateBackup::remove() const {
    return std::remove(backup_file_path_.c_str()) == 0;
}
}