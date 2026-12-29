// core/src/turbo_control.cpp
#include "bettercpu/turbo_control.hpp"

#include <string>
#include <fstream>





namespace bettercpu {
namespace {
constexpr const char* kIntelNoTurboPath = "/sys/devices/system/cpu/intel_pstate/no_turbo";
constexpr const char* kGenericBoostPath = "/sys/devices/system/cpu/cpufreq/boost";


bool read_flag(const std::string& path, int& value) {
    std::ifstream file(path);

    if (!file.is_open()) {
        return false;
    }

    file >> value;


    return !file.fail();
}


bool write_flag(const std::string& path, int value) {
    std::ofstream file(path);

    if (!file.is_open()) {
        return false;
    }

    file << value;


    return file.good();
}
}


bool TurboControl::is_supported() const {
    int value = 0;


    return read_flag(kIntelNoTurboPath, value) || read_flag(kGenericBoostPath, value);
}


std::optional<bool> TurboControl::is_enabled() const {
    int value = 0;

    if (read_flag(kIntelNoTurboPath, value)) {
        return value == 0;
    }

    if (read_flag(kGenericBoostPath, value)) {
        return value == 1;
    }


    return std::nullopt;
}


bool TurboControl::set_enabled(bool enabled) const {
    int probe = 0;

    if (read_flag(kIntelNoTurboPath, probe)) {
        int no_turbo_value = 1;

        if (enabled) {
            no_turbo_value = 0;
        }

        return write_flag(kIntelNoTurboPath, no_turbo_value);
    }

    if (read_flag(kGenericBoostPath, probe)) {
        int boost_value = 0;

        if (enabled) {
            boost_value = 1;
        }

        return write_flag(kGenericBoostPath, boost_value);
    }


    return false;
}
}