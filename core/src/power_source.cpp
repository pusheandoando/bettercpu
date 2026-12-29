// core/src/power_source.cpp
#include "bettercpu/power_source.hpp"

#include <string>
#include <fstream>
#include <dirent.h>





namespace bettercpu {
namespace {
std::string read_attribute(const std::string& path) {
    std::ifstream file(path);
    std::string value;
    std::getline(file, value);


    return value;
}
}


bool PowerSource::is_on_battery() const {
    const std::string root = "/sys/class/power_supply/";
    DIR* dir = opendir(root.c_str());

    if (dir == nullptr) {
        return false;
    }

    bool discharging = false;
    struct dirent* entry;

    while ((entry = readdir(dir)) != nullptr) {
        std::string supply_path = root + entry->d_name;

        // Peripheral batteries such as wireless mice report the "Device" scope and say nothing about the host
        if (read_attribute(supply_path + "/type") != "Battery" || read_attribute(supply_path + "/scope") == "Device") {
            continue;
        }

        if (read_attribute(supply_path + "/status") == "Discharging") {
            discharging = true;
            break;
        }
    }

    closedir(dir);


    return discharging;
}
}