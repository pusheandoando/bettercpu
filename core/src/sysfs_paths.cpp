// core/src/sysfs_paths.cpp
#include "bettercpu/sysfs_paths.hpp"





namespace bettercpu {
namespace {
std::string cpu_directory(int cpu_id) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id);
}
}


std::string cpufreq_path(int cpu_id, const std::string& attribute) {
    return cpu_directory(cpu_id) + "/cpufreq/" + attribute;
}


std::string power_path(int cpu_id, const std::string& attribute) {
    return cpu_directory(cpu_id) + "/power/" + attribute;
}
}