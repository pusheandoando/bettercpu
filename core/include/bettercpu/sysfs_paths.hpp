// core/include/bettercpu/sysfs_paths.hpp
#pragma once

#include <string>





namespace bettercpu {
std::string cpufreq_path(int cpu_id, const std::string& attribute);
std::string power_path(int cpu_id, const std::string& attribute);
}