// core/include/bettercpu/cpu_thermal.hpp
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>





namespace bettercpu {
struct CpuTemperatureReading {
    std::string source_path;
    int64_t millidegrees;
};


/*
Only sensors that belong to the CPU package are ever considered. Discrete GPUs,
NVMe controllers and chipset zones expose the same sysfs shape, so an allowlist
is used instead of a denylist: a driver loaded later cannot widen it.
*/
class CpuThermal {
public:
    std::optional<CpuTemperatureReading> read_package_temperature() const;

private:
    std::optional<CpuTemperatureReading> read_from_cpu_hwmon() const;
    std::optional<CpuTemperatureReading> read_from_cpu_thermal_zone() const;
    std::vector<std::string> list_entries(const std::string& parent_path, const std::string& prefix) const;
    std::string read_first_line(const std::string& path) const;
    bool is_cpu_hwmon_name(const std::string& hwmon_name) const;
    bool is_cpu_package_label(const std::string& label) const;
    bool is_cpu_thermal_zone_type(const std::string& zone_type) const;
};
}