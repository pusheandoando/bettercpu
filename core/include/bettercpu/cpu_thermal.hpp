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


struct ThermalLimits {
    int64_t recovery_millidegrees;
    int64_t passive_millidegrees;
    int64_t critical_millidegrees;
};


// Only CPU package sensors are allowed: an allowlist cannot be widened by GPU, NVMe or chipset drivers loaded later
class CpuThermal {
public:
    std::optional<CpuTemperatureReading> read_package_temperature() const;
    ThermalLimits read_limits() const;

private:
    std::optional<int64_t> read_hardware_trip_millidegrees() const;
    std::optional<CpuTemperatureReading> read_from_cpu_hwmon() const;
    std::optional<CpuTemperatureReading> read_from_cpu_thermal_zone() const;
    std::vector<std::string> list_entries(const std::string& parent_path, const std::string& prefix) const;
    std::string read_first_line(const std::string& path) const;
    bool is_cpu_hwmon_name(const std::string& hwmon_name) const;
    bool is_cpu_package_label(const std::string& label) const;
    bool is_cpu_thermal_zone_type(const std::string& zone_type) const;
};
}