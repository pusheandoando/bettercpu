// core/src/cpu_thermal.cpp
#include "bettercpu/cpu_thermal.hpp"
#include "bettercpu/string_utils.hpp"

#include <array>
#include <string>
#include <fstream>
#include <dirent.h>
#include <exception>
#include <algorithm>





namespace bettercpu {
namespace {
// Used only when the hardware publishes no trip point at all
constexpr int64_t kDefaultTripMillidegrees = 100000;
constexpr int64_t kLowestPlausibleTripMillidegrees = 60000;
constexpr int64_t kHighestPlausibleTripMillidegrees = 125000;
constexpr int64_t kRecoveryPercentOfTrip = 78;
constexpr int64_t kPassivePercentOfTrip = 88;
constexpr int64_t kCriticalPercentOfTrip = 95;


constexpr std::array<const char*, 7> kCpuHwmonNames = {
    "coretemp",
    "k10temp",
    "k8temp",
    "zenpower",
    "zenpower3",
    "cpu_thermal",
    "cpu-thermal",
};


constexpr std::array<const char*, 5> kCpuPackageLabels = {
    "package id 0",
    "tctl",
    "tdie",
    "cpu",
    "physical id 0",
};


constexpr std::array<const char*, 6> kCpuThermalZoneTypes = {
    "x86_pkg_temp",
    "cpu-thermal",
    "cpu_thermal",
    "soc_thermal",
    "cpu-therm",
    "tcpu",
};


bool ends_with(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}


void keep_lowest_plausible_trip(std::optional<int64_t>& lowest_trip, const std::string& raw_value) {
    int64_t trip = 0;

    try {
        trip = std::stoll(raw_value);
    } catch (const std::exception&) {
        return;
    }

    if (trip < kLowestPlausibleTripMillidegrees || trip > kHighestPlausibleTripMillidegrees) {
        return;
    }

    if (!lowest_trip.has_value() || trip < lowest_trip.value()) {
        lowest_trip = trip;
    }
}


template <size_t Count> bool matches_any(const std::string& value, const std::array<const char*, Count>& candidates) {
    for (const char* candidate : candidates) {
        if (value == candidate) {
            return true;
        }
    }


    return false;
}
}


std::string CpuThermal::read_first_line(const std::string& path) const {
    std::ifstream file(path);

    if (!file.is_open()) {
        return "";
    }

    std::string line;
    std::getline(file, line);


    return trim(line);
}


std::vector<std::string> CpuThermal::list_entries(const std::string& parent_path, const std::string& prefix) const {
    std::vector<std::string> entries;
    DIR* dir = opendir(parent_path.c_str());

    if (dir == nullptr) {
        return entries;
    }

    struct dirent* entry;

    while ((entry = readdir(dir)) != nullptr) {
        std::string name(entry->d_name);

        if (name.rfind(prefix, 0) == 0) {
            entries.push_back(name);
        }
    }

    closedir(dir);
    std::sort(entries.begin(), entries.end());


    return entries;
}


bool CpuThermal::is_cpu_hwmon_name(const std::string& hwmon_name) const {
    std::string normalized_name = to_lowercase(hwmon_name);


    return matches_any(normalized_name, kCpuHwmonNames);
}


bool CpuThermal::is_cpu_package_label(const std::string& label) const {
    std::string normalized_label = to_lowercase(label);


    return matches_any(normalized_label, kCpuPackageLabels);
}


bool CpuThermal::is_cpu_thermal_zone_type(const std::string& zone_type) const {
    std::string normalized_type = to_lowercase(zone_type);


    return matches_any(normalized_type, kCpuThermalZoneTypes);
}


std::optional<CpuTemperatureReading> CpuThermal::read_from_cpu_hwmon() const {
    std::optional<CpuTemperatureReading> best_reading;

    for (const auto& hwmon_entry : list_entries("/sys/class/hwmon", "hwmon")) {
        std::string hwmon_path = "/sys/class/hwmon/" + hwmon_entry;

        std::string hwmon_name = read_first_line(hwmon_path + "/name");

        if (!is_cpu_hwmon_name(hwmon_name)) {
            continue;
        }

        for (const auto& input_entry : list_entries(hwmon_path, "temp")) {
            size_t input_suffix = input_entry.find("_input");

            if (input_suffix == std::string::npos) {
                continue;
            }

            std::string input_path = hwmon_path + "/" + input_entry;
            std::string raw_value = read_first_line(input_path);

            if (raw_value.empty()) {
                continue;
            }

            int64_t millidegrees = 0;

            try {
                millidegrees = std::stoll(raw_value);
            } catch (const std::exception&) {
                continue;
            }

            std::string label_entry = input_entry.substr(0, input_suffix) + "_label";
            CpuTemperatureReading reading{};
            reading.source_path = input_path;
            reading.millidegrees = millidegrees;

            std::string label = read_first_line(hwmon_path + "/" + label_entry);

            if (is_cpu_package_label(label)) {
                return reading;
            }

            if (!best_reading.has_value() || millidegrees > best_reading->millidegrees) {
                best_reading = reading;
            }
        }
    }


    return best_reading;
}


std::optional<CpuTemperatureReading> CpuThermal::read_from_cpu_thermal_zone() const {
    std::optional<CpuTemperatureReading> best_reading;

    for (const auto& zone_entry : list_entries("/sys/class/thermal", "thermal_zone")) {
        std::string zone_path = "/sys/class/thermal/" + zone_entry;

        std::string zone_type = read_first_line(zone_path + "/type");

        if (!is_cpu_thermal_zone_type(zone_type)) {
            continue;
        }

        std::string raw_value = read_first_line(zone_path + "/temp");

        if (raw_value.empty()) {
            continue;
        }

        int64_t millidegrees = 0;

        try {
            millidegrees = std::stoll(raw_value);
        } catch (const std::exception&) {
            continue;
        }

        if (!best_reading.has_value() || millidegrees > best_reading->millidegrees) {
            CpuTemperatureReading reading{};
            reading.source_path = zone_path;
            reading.millidegrees = millidegrees;
            best_reading = reading;
        }
    }


    return best_reading;
}


std::optional<int64_t> CpuThermal::read_hardware_trip_millidegrees() const {
    std::optional<int64_t> lowest_trip;

    for (const auto& hwmon_entry : list_entries("/sys/class/hwmon", "hwmon")) {
        std::string hwmon_path = "/sys/class/hwmon/" + hwmon_entry;

        std::string hwmon_name = read_first_line(hwmon_path + "/name");

        if (!is_cpu_hwmon_name(hwmon_name)) {
            continue;
        }

        for (const auto& entry : list_entries(hwmon_path, "temp")) {
            if (ends_with(entry, "_crit")) {
                std::string raw_trip = read_first_line(hwmon_path + "/" + entry);
                keep_lowest_plausible_trip(lowest_trip, raw_trip);
            }
        }
    }

    for (const auto& zone_entry : list_entries("/sys/class/thermal", "thermal_zone")) {
        std::string zone_path = "/sys/class/thermal/" + zone_entry;

        std::string zone_type = read_first_line(zone_path + "/type");

        if (!is_cpu_thermal_zone_type(zone_type)) {
            continue;
        }

        for (const auto& entry : list_entries(zone_path, "trip_point_")) {
            if (!ends_with(entry, "_type")) {
                continue;
            }

            std::string trip_type = read_first_line(zone_path + "/" + entry);

            if (trip_type != "critical" && trip_type != "hot") {
                continue;
            }

            std::string temperature_entry = entry.substr(0, entry.size() - 5) + "_temp";
            std::string raw_trip = read_first_line(zone_path + "/" + temperature_entry);
            keep_lowest_plausible_trip(lowest_trip, raw_trip);
        }
    }


    return lowest_trip;
}


ThermalLimits CpuThermal::read_limits() const {
    std::optional<int64_t> hardware_trip = read_hardware_trip_millidegrees();
    int64_t trip = hardware_trip.value_or(kDefaultTripMillidegrees);

    ThermalLimits limits{};
    limits.recovery_millidegrees = trip * kRecoveryPercentOfTrip / 100;
    limits.passive_millidegrees = trip * kPassivePercentOfTrip / 100;
    limits.critical_millidegrees = trip * kCriticalPercentOfTrip / 100;


    return limits;
}


std::optional<CpuTemperatureReading> CpuThermal::read_package_temperature() const {
    std::optional<CpuTemperatureReading> hwmon_reading = read_from_cpu_hwmon();

    if (hwmon_reading.has_value()) {
        return hwmon_reading;
    }


    return read_from_cpu_thermal_zone();
}
}