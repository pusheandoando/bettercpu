// core/src/monitor.cpp
#include "bettercpu/monitor.hpp"

#include <cmath>
#include <array>
#include <cctype>
#include <numeric>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <exception>
#include <algorithm>
#include <sys/utsname.h>





namespace bettercpu {
namespace {
constexpr std::array<const char*, 7> kNonCpuHwmonNames = {
    "amdgpu",
    "nouveau",
    "nvidia",
    "radeon",
    "i915",
    "xe",
    "nvme",
};


std::vector<std::string> list_hwmon_directories() {
    std::vector<std::string> directories;
    DIR* dir = opendir("/sys/class/hwmon");

    if (dir == nullptr) {
        return directories;
    }

    struct dirent* entry;

    while ((entry = readdir(dir)) != nullptr) {
        std::string name(entry->d_name);

        if (name.rfind("hwmon", 0) == 0) {
            directories.push_back("/sys/class/hwmon/" + name);
        }
    }

    closedir(dir);
    std::sort(directories.begin(), directories.end());

    return directories;
}


std::string to_lowercase(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });

    return result;
}


bool is_non_cpu_hwmon(const std::string& hwmon_name) {
    for (const char* candidate : kNonCpuHwmonNames) {
        if (hwmon_name.rfind(candidate, 0) == 0) {
            return true;
        }
    }

    return false;
}


bool is_cpu_core_voltage_label(const std::string& label) {
    return label.find("vcore") != std::string::npos || label.find("core voltage") != std::string::npos || label.find("vddcr_cpu") != std::string::npos;
}
}


Monitor::Monitor():
    identity_{},
    window_start_aggregate_times_{},
    has_window_start_(false),
    previous_throttle_count_(0),
    has_previous_throttle_count_(false) {
    std::vector<CpuCoreInfo> cores = topology_.discover_cores();
    std::sort(cores.begin(), cores.end(), [](const CpuCoreInfo& a, const CpuCoreInfo& b) {
        return a.cpu_id < b.cpu_id;
    });

    for (const auto& core : cores) {
        if (core.is_online) {
            online_cores_.push_back(core);
        }
    }

    identity_ = read_identity(cores);
}


std::string Monitor::read_first_line(const std::string& path) const {
    std::ifstream file(path);

    if (!file.is_open()) {
        return "";
    }

    std::string line;
    std::getline(file, line);

    return line;
}


std::string Monitor::read_model_name() const {
    std::ifstream file("/proc/cpuinfo");

    if (!file.is_open()) {
        return "";
    }

    std::string line;

    while (std::getline(file, line)) {
        if (line.rfind("model name", 0) != 0) {
            continue;
        }

        size_t colon_position = line.find(':');

        if (colon_position == std::string::npos) {
            continue;
        }

        std::string value = line.substr(colon_position + 1);
        size_t first_non_space = value.find_first_not_of(' ');

        if (first_non_space == std::string::npos) {
            return "";
        }

        return value.substr(first_non_space);
    }

    return "";
}


std::string Monitor::read_architecture() const {
    struct utsname system_info{};

    if (uname(&system_info) != 0) {
        return "";
    }

    return std::string(system_info.machine);
}


std::optional<uint64_t> Monitor::read_cache_size_kb() const {
    std::string cache_directory = "/sys/devices/system/cpu/cpu0/cache";
    DIR* dir = opendir(cache_directory.c_str());

    if (dir == nullptr) {
        return std::nullopt;
    }

    struct dirent* entry;
    uint64_t highest_level_size_kb = 0;
    int highest_level_seen = -1;

    while ((entry = readdir(dir)) != nullptr) {
        std::string name(entry->d_name);

        if (name.rfind("index", 0) != 0) {
            continue;
        }

        std::ifstream level_file(cache_directory + "/" + name + "/level");
        std::ifstream size_file(cache_directory + "/" + name + "/size");

        if (!level_file.is_open() || !size_file.is_open()) {
            continue;
        }

        int level = 0;
        level_file >> level;

        std::string size_token;
        size_file >> size_token;

        if (size_token.empty()) {
            continue;
        }

        uint64_t size_kb = 0;

        try {
            size_kb = static_cast<uint64_t>(std::stoull(size_token));
        } catch (const std::exception&) {
            continue;
        }

        if (level > highest_level_seen) {
            highest_level_seen = level;
            highest_level_size_kb = size_kb;
        }
    }

    closedir(dir);

    if (highest_level_seen == -1) {
        return std::nullopt;
    }

    return highest_level_size_kb;
}


double Monitor::read_hardware_min_freq_ghz(int cpu_id) const {
    std::string path = "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/cpufreq/cpuinfo_min_freq";
    std::ifstream file(path);
    uint64_t freq_khz = 0;

    if (file.is_open()) {
        file >> freq_khz;
    }

    return static_cast<double>(freq_khz) / 1000000.0;
}


double Monitor::read_hardware_max_freq_ghz(int cpu_id) const {
    std::string path = "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/cpufreq/cpuinfo_max_freq";
    std::ifstream file(path);
    uint64_t freq_khz = 0;

    if (file.is_open()) {
        file >> freq_khz;
    }

    return static_cast<double>(freq_khz) / 1000000.0;
}


double Monitor::read_current_freq_ghz(int cpu_id) const {
    std::string path = "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/cpufreq/scaling_cur_freq";
    std::ifstream file(path);
    uint64_t freq_khz = 0;

    if (file.is_open()) {
        file >> freq_khz;
    }

    return static_cast<double>(freq_khz) / 1000000.0;
}


double Monitor::read_average_freq_ghz() const {
    double total_ghz = 0.0;
    int counted_cores = 0;

    for (const auto& core : online_cores_) {
        double freq_ghz = read_current_freq_ghz(core.cpu_id);

        if (freq_ghz > 0.0) {
            total_ghz += freq_ghz;
            counted_cores++;
        }
    }

    if (counted_cores == 0) {
        return 0.0;
    }

    return total_ghz / static_cast<double>(counted_cores);
}





CpuIdentity Monitor::read_identity(const std::vector<CpuCoreInfo>& cores) const {
    CpuIdentity identity{};
    identity.model_name = read_model_name();
    identity.architecture = read_architecture();
    identity.total_cores = static_cast<int>(cores.size());
    identity.online_cores = 0;

    int reference_cpu_id = 0;
    bool has_reference_cpu = false;

    for (const auto& core : cores) {
        if (!core.is_online) {
            continue;
        }

        identity.online_cores += 1;

        if (!has_reference_cpu) {
            reference_cpu_id = core.cpu_id;
            has_reference_cpu = true;
        }
    }

    if (has_reference_cpu) {
        identity.min_freq_ghz = read_hardware_min_freq_ghz(reference_cpu_id);
        identity.max_freq_ghz = read_hardware_max_freq_ghz(reference_cpu_id);
    } else {
        identity.min_freq_ghz = 0.0;
        identity.max_freq_ghz = 0.0;
    }

    identity.cache_size_kb = read_cache_size_kb();

    return identity;
}





std::optional<double> Monitor::read_temperature_celsius() const {
    std::optional<CpuTemperatureReading> reading = cpu_thermal_.read_package_temperature();

    if (!reading.has_value()) {
        return std::nullopt;
    }

    return static_cast<double>(reading->millidegrees) / 1000.0;
}


std::optional<double> Monitor::read_voltage_volts() const {
    for (const auto& hwmon_directory : list_hwmon_directories()) {
        if (is_non_cpu_hwmon(to_lowercase(read_first_line(hwmon_directory + "/name")))) {
            continue;
        }

        DIR* dir = opendir(hwmon_directory.c_str());

        if (dir == nullptr) {
            continue;
        }

        struct dirent* entry;
        std::optional<double> voltage;

        while ((entry = readdir(dir)) != nullptr) {
            std::string name(entry->d_name);
            size_t label_suffix = name.find("_label");

            if (name.rfind("in", 0) != 0 || label_suffix == std::string::npos) {
                continue;
            }

            if (!is_cpu_core_voltage_label(to_lowercase(read_first_line(hwmon_directory + "/" + name)))) {
                continue;
            }

            std::string input_attribute_name = name.substr(0, label_suffix) + "_input";
            std::ifstream input_file(hwmon_directory + "/" + input_attribute_name);

            if (!input_file.is_open()) {
                continue;
            }

            double millivolts = 0.0;
            input_file >> millivolts;

            if (input_file.fail()) {
                continue;
            }

            voltage = millivolts / 1000.0;
            break;
        }

        closedir(dir);

        if (voltage.has_value()) {
            return voltage;
        }
    }

    return std::nullopt;
}


std::optional<uint64_t> Monitor::read_throttle_event_count() const {
    uint64_t total_count = 0;
    bool found_any_counter = false;
    bool package_counted = false;

    for (const auto& core : online_cores_) {
        std::string throttle_directory = "/sys/devices/system/cpu/cpu" + std::to_string(core.cpu_id) + "/thermal_throttle/";
        std::ifstream core_throttle_file(throttle_directory + "core_throttle_count");

        if (core_throttle_file.is_open()) {
            uint64_t core_throttle_count = 0;
            core_throttle_file >> core_throttle_count;

            if (!core_throttle_file.fail()) {
                total_count += core_throttle_count;
                found_any_counter = true;
            }
        }

        if (package_counted) {
            continue;
        }

        std::ifstream package_throttle_file(throttle_directory + "package_throttle_count");

        if (!package_throttle_file.is_open()) {
            continue;
        }

        uint64_t package_throttle_count = 0;
        package_throttle_file >> package_throttle_count;

        if (!package_throttle_file.fail()) {
            total_count += package_throttle_count;
            found_any_counter = true;
            package_counted = true;
        }
    }

    if (!found_any_counter) {
        return std::nullopt;
    }

    return total_count;
}


std::optional<uint64_t> Monitor::read_hardware_error_count() const {
    std::string edac_directory = "/sys/devices/system/edac/mc";
    DIR* dir = opendir(edac_directory.c_str());

    if (dir == nullptr) {
        return std::nullopt;
    }

    struct dirent* entry;
    uint64_t total_errors = 0;
    bool found_any_controller = false;

    while ((entry = readdir(dir)) != nullptr) {
        std::string name(entry->d_name);

        if (name.rfind("mc", 0) != 0 || name == "mc") {
            continue;
        }

        std::ifstream ce_file(edac_directory + "/" + name + "/ce_count");
        std::ifstream ue_file(edac_directory + "/" + name + "/ue_count");

        if (!ce_file.is_open() || !ue_file.is_open()) {
            continue;
        }

        uint64_t ce_count = 0;
        uint64_t ue_count = 0;
        ce_file >> ce_count;
        ue_file >> ue_count;

        total_errors += ce_count + ue_count;
        found_any_controller = true;
    }

    closedir(dir);

    if (!found_any_controller) {
        return std::nullopt;
    }

    return total_errors;
}


double Monitor::compute_frequency_stability_percent() {
    if (recent_frequencies_ghz_.size() < 2) {
        return 100.0;
    }

    double mean = std::accumulate(recent_frequencies_ghz_.begin(), recent_frequencies_ghz_.end(), 0.0) / static_cast<double>(recent_frequencies_ghz_.size());

    if (mean <= 0.0) {
        return 100.0;
    }

    double variance_sum = 0.0;

    for (double sample_value : recent_frequencies_ghz_) {
        double deviation = sample_value - mean;
        variance_sum += deviation * deviation;
    }

    double standard_deviation = std::sqrt(variance_sum / static_cast<double>(recent_frequencies_ghz_.size()));
    double coefficient_of_variation = standard_deviation / mean;

    return std::clamp(100.0 - (coefficient_of_variation * 100.0), 0.0, 100.0);
}


std::string Monitor::compute_temperature_trend_label(double current_temperature) {
    recent_temperatures_celsius_.push_back(current_temperature);

    if (recent_temperatures_celsius_.size() > kHistoryWindowSize) {
        recent_temperatures_celsius_.pop_front();
    }

    if (recent_temperatures_celsius_.size() < 3) {
        return "Gathering data";
    }

    size_t sample_count = recent_temperatures_celsius_.size();
    double mean_index = static_cast<double>(sample_count - 1) / 2.0;
    double mean_temperature = std::accumulate(recent_temperatures_celsius_.begin(), recent_temperatures_celsius_.end(), 0.0) / static_cast<double>(sample_count);

    double numerator = 0.0;
    double denominator = 0.0;

    for (size_t index = 0; index < sample_count; index++) {
        double index_deviation = static_cast<double>(index) - mean_index;
        numerator += index_deviation * (recent_temperatures_celsius_[index] - mean_temperature);
        denominator += index_deviation * index_deviation;
    }

    if (denominator == 0.0) {
        return "Stable";
    }

    double slope_per_sample = numerator / denominator;

    if (slope_per_sample > 0.3) {
        return "Rising";
    }

    if (slope_per_sample < -0.3) {
        return "Falling";
    }

    return "Stable";
}


int Monitor::compute_health_score(const CpuHealthSnapshot& health) const {
    int score = 100;

    if (health.temperature_status == MetricStatus::Ok) {
        if (health.temperature_celsius >= 90.0) {
            score -= 35;
        } else if (health.temperature_celsius >= 80.0) {
            score -= 20;
        } else if (health.temperature_celsius >= 70.0) {
            score -= 8;
        }
    }

    if (health.throttling_status == MetricStatus::Ok && health.thermal_throttling_active) {
        score -= 20;
    }

    if (health.hardware_error_status == MetricStatus::Ok && health.hardware_error_count > 0) {
        score -= 25;
    }

    if (health.frequency_stability_status == MetricStatus::Ok) {
        if (health.frequency_stability_percent < 80.0) {
            score -= 15;
        } else if (health.frequency_stability_percent < 90.0) {
            score -= 7;
        }
    }

    if (health.temperature_trend_status == MetricStatus::Ok && health.temperature_trend_label == "Rising") {
        score -= 5;
    }

    return std::clamp(score, 0, 100);
}


std::string Monitor::health_status_label_for_score(int score) const {
    if (score >= 85) {
        return "HEALTHY";
    }

    if (score >= 60) {
        return "DEGRADED";
    }

    return "CRITICAL";
}





CpuHealthSnapshot Monitor::build_health_snapshot() {
    CpuHealthSnapshot health{};
    std::optional<double> temperature = read_temperature_celsius();

    if (temperature.has_value()) {
        health.temperature_celsius = temperature.value();
        health.temperature_status = MetricStatus::Ok;
        health.temperature_trend_label = compute_temperature_trend_label(temperature.value());
        health.temperature_trend_status = MetricStatus::Ok;
    } else {
        health.temperature_celsius = 0.0;
        health.temperature_status = MetricStatus::NotAvailable;
        health.temperature_trend_label = "N/A";
        health.temperature_trend_status = MetricStatus::NotAvailable;
    }

    std::optional<double> voltage = read_voltage_volts();

    if (voltage.has_value()) {
        health.voltage_volts = voltage.value();
        health.voltage_status = MetricStatus::Ok;
    } else {
        health.voltage_volts = 0.0;
        health.voltage_status = MetricStatus::NotAvailable;
    }

    double average_freq_ghz = read_average_freq_ghz();
    health.current_freq_ghz = average_freq_ghz;
    health.frequency_status = average_freq_ghz > 0.0 ? MetricStatus::Ok : MetricStatus::NotAvailable;

    if (health.frequency_status == MetricStatus::Ok) {
        recent_frequencies_ghz_.push_back(average_freq_ghz);

        if (recent_frequencies_ghz_.size() > kHistoryWindowSize) {
            recent_frequencies_ghz_.pop_front();
        }

        health.frequency_stability_percent = compute_frequency_stability_percent();
        health.frequency_stability_status = MetricStatus::Ok;
    } else {
        health.frequency_stability_percent = 0.0;
        health.frequency_stability_status = MetricStatus::NotAvailable;
    }

    std::optional<uint64_t> throttle_count = read_throttle_event_count();

    if (throttle_count.has_value()) {
        health.thermal_throttling_active = has_previous_throttle_count_ && throttle_count.value() > previous_throttle_count_;
        previous_throttle_count_ = throttle_count.value();
        has_previous_throttle_count_ = true;
        health.throttling_status = MetricStatus::Ok;
    } else {
        health.thermal_throttling_active = false;
        health.throttling_status = MetricStatus::NotAvailable;
    }

    std::optional<uint64_t> hardware_errors = read_hardware_error_count();

    if (hardware_errors.has_value()) {
        health.hardware_error_count = hardware_errors.value();
        health.hardware_error_status = MetricStatus::Ok;
    } else {
        health.hardware_error_count = 0;
        health.hardware_error_status = MetricStatus::NotAvailable;
    }

    health.health_score = compute_health_score(health);
    health.health_status_label = health_status_label_for_score(health.health_score);

    return health;
}





void Monitor::begin_window() {
    CpuStatSnapshot stat_snapshot = cpu_stat_reader_.read_snapshot();
    window_start_per_cpu_times_ = stat_snapshot.per_cpu;

    if (stat_snapshot.aggregate_valid) {
        window_start_aggregate_times_ = stat_snapshot.aggregate;
        has_window_start_ = true;
    }
}





MonitorSnapshot Monitor::end_window() {
    MonitorSnapshot snapshot{};
    snapshot.identity = identity_;

    CpuStatSnapshot stat_snapshot = cpu_stat_reader_.read_snapshot();

    if (has_window_start_ && stat_snapshot.aggregate_valid) {
        snapshot.overall_usage_percent = cpu_stat_reader_.delta_usage_percent(window_start_aggregate_times_, stat_snapshot.aggregate);
    } else {
        snapshot.overall_usage_percent = 0.0;
    }

    for (const auto& core : online_cores_) {
        CoreUsageSample core_usage{};
        core_usage.cpu_id = core.cpu_id;
        core_usage.usage_percent = 0.0;

        auto current_iterator = stat_snapshot.per_cpu.find(core.cpu_id);
        auto window_start_iterator = window_start_per_cpu_times_.find(core.cpu_id);

        if (current_iterator != stat_snapshot.per_cpu.end() && window_start_iterator != window_start_per_cpu_times_.end()) {
            core_usage.usage_percent = cpu_stat_reader_.delta_usage_percent(window_start_iterator->second, current_iterator->second);
        }

        snapshot.per_core_usage.push_back(core_usage);
    }

    window_start_per_cpu_times_ = stat_snapshot.per_cpu;

    if (stat_snapshot.aggregate_valid) {
        window_start_aggregate_times_ = stat_snapshot.aggregate;
        has_window_start_ = true;
    }

    snapshot.health = build_health_snapshot();

    return snapshot;
}
}