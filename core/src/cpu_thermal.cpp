// core/src/cpu_thermal.cpp
#include "bettercpu/cpu_thermal.hpp"

#include <array>
#include <cctype>
#include <string>
#include <fstream>
#include <dirent.h>
#include <exception>
#include <algorithm>





namespace bettercpu {
namespace {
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


std::string to_lowercase(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });

    return result;
}


std::string trim(const std::string& text) {
    size_t first = text.find_first_not_of(" \t\r\n");

    if (first == std::string::npos) {
        return "";
    }

    size_t last = text.find_last_not_of(" \t\r\n");

    return text.substr(first, last - first + 1);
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
    return matches_any(to_lowercase(hwmon_name), kCpuHwmonNames);
}


bool CpuThermal::is_cpu_package_label(const std::string& label) const {
    return matches_any(to_lowercase(label), kCpuPackageLabels);
}


bool CpuThermal::is_cpu_thermal_zone_type(const std::string& zone_type) const {
    return matches_any(to_lowercase(zone_type), kCpuThermalZoneTypes);
}


std::optional<CpuTemperatureReading> CpuThermal::read_from_cpu_hwmon() const {
    std::optional<CpuTemperatureReading> best_reading;

    for (const auto& hwmon_entry : list_entries("/sys/class/hwmon", "hwmon")) {
        std::string hwmon_path = "/sys/class/hwmon/" + hwmon_entry;

        if (!is_cpu_hwmon_name(read_first_line(hwmon_path + "/name"))) {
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

            if (is_cpu_package_label(read_first_line(hwmon_path + "/" + label_entry))) {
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

        if (!is_cpu_thermal_zone_type(read_first_line(zone_path + "/type"))) {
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


std::optional<CpuTemperatureReading> CpuThermal::read_package_temperature() const {
    std::optional<CpuTemperatureReading> hwmon_reading = read_from_cpu_hwmon();

    if (hwmon_reading.has_value()) {
        return hwmon_reading;
    }

    return read_from_cpu_thermal_zone();
}
}