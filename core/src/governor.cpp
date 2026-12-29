// core/src/governor.cpp
#include "bettercpu/governor.hpp"
#include "bettercpu/sysfs_paths.hpp"

#include <fstream>





namespace bettercpu {
namespace {
bool write_value(const std::string& path, const std::string& value) {
    std::ofstream out(path);

    if (!out.is_open()) {
        return false;
    }

    out << value;


    return out.good();
}


uint64_t read_frequency_khz(int cpu_id, const std::string& attribute) {
    std::string path = cpufreq_path(cpu_id, attribute);
    std::ifstream file(path);
    uint64_t freq_khz = 0;

    if (file.is_open()) {
        file >> freq_khz;
    }


    return freq_khz;
}
}


std::string Governor::current_governor(int cpu_id) const {
    std::string path = cpufreq_path(cpu_id, "scaling_governor");
    std::ifstream file(path);
    std::string governor_name;

    if (file.is_open()) {
        file >> governor_name;
    }


    return governor_name;
}


uint64_t Governor::current_max_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpu_id, "scaling_max_freq");
}


uint64_t Governor::current_min_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpu_id, "scaling_min_freq");
}


uint64_t Governor::hardware_max_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpu_id, "cpuinfo_max_freq");
}


uint64_t Governor::hardware_min_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpu_id, "cpuinfo_min_freq");
}


// base_frequency (intel_pstate) and lowest_nonlinear_freq (amd-pstate) mark where throttling further stops paying off
uint64_t Governor::sustainable_floor_khz(int cpu_id) const {
    uint64_t base_khz = read_frequency_khz(cpu_id, "base_frequency");

    if (base_khz > 0) {
        return base_khz;
    }

    uint64_t nonlinear_khz = read_frequency_khz(cpu_id, "amd_pstate_lowest_nonlinear_freq");

    if (nonlinear_khz > 0) {
        return nonlinear_khz;
    }

    uint64_t minimum_khz = hardware_min_freq_khz(cpu_id);
    uint64_t maximum_khz = hardware_max_freq_khz(cpu_id);


    return (minimum_khz + maximum_khz) / 2;
}


// The attribute holds a driver defined token such as balance_performance, not a number, so it is kept verbatim for both policy decisions and state restoration
std::optional<std::string> Governor::current_epp(int cpu_id) const {
    std::string path = cpufreq_path(cpu_id, "energy_performance_preference");
    std::ifstream file(path);

    if (!file.is_open()) {
        return std::nullopt;
    }

    std::string epp_value;
    file >> epp_value;

    if (epp_value.empty()) {
        return std::nullopt;
    }


    return epp_value;
}


std::optional<int> Governor::current_energy_perf_bias(int cpu_id) const {
    std::string path = power_path(cpu_id, "energy_perf_bias");
    std::ifstream file(path);

    if (!file.is_open()) {
        return std::nullopt;
    }

    int bias_value = 0;
    file >> bias_value;

    if (file.fail()) {
        return std::nullopt;
    }


    return bias_value;
}


bool Governor::set_governor(int cpu_id, const std::string& governor) const {
    std::string path = cpufreq_path(cpu_id, "scaling_governor");


    return write_value(path, governor);
}


bool Governor::set_max_freq_khz(int cpu_id, uint64_t freq_khz) const {
    std::string path = cpufreq_path(cpu_id, "scaling_max_freq");
    std::string value = std::to_string(freq_khz);


    return write_value(path, value);
}


bool Governor::set_min_freq_khz(int cpu_id, uint64_t freq_khz) const {
    std::string path = cpufreq_path(cpu_id, "scaling_min_freq");
    std::string value = std::to_string(freq_khz);


    return write_value(path, value);
}


bool Governor::set_epp(int cpu_id, const std::string& epp_value) const {
    std::string path = cpufreq_path(cpu_id, "energy_performance_preference");


    return write_value(path, epp_value);
}


bool Governor::set_energy_perf_bias(int cpu_id, int bias_value) const {
    std::string path = power_path(cpu_id, "energy_perf_bias");
    std::string value = std::to_string(bias_value);


    return write_value(path, value);
}





CpuFreqState Governor::snapshot(int cpu_id) const {
    CpuFreqState state{};
    state.cpu_id = cpu_id;
    state.governor = current_governor(cpu_id);
    state.min_freq_khz = current_min_freq_khz(cpu_id);
    state.max_freq_khz = current_max_freq_khz(cpu_id);
    state.epp_value = current_epp(cpu_id);
    state.energy_perf_bias = current_energy_perf_bias(cpu_id);


    return state;
}





bool Governor::restore(const CpuFreqState& state) const {
    bool success = true;

    if (!state.governor.empty()) {
        success &= set_governor(state.cpu_id, state.governor);
    }

    // The kernel rejects a maximum below the current minimum, so the floor is dropped to the hardware minimum before the target window is reapplied
    uint64_t hardware_min = hardware_min_freq_khz(state.cpu_id);

    if (hardware_min > 0) {
        set_min_freq_khz(state.cpu_id, hardware_min);
    }

    success &= set_max_freq_khz(state.cpu_id, state.max_freq_khz);
    success &= set_min_freq_khz(state.cpu_id, state.min_freq_khz);

    if (state.epp_value.has_value()) {
        success &= set_epp(state.cpu_id, state.epp_value.value());
    }

    if (state.energy_perf_bias.has_value()) {
        success &= set_energy_perf_bias(state.cpu_id, state.energy_perf_bias.value());
    }


    return success;
}
}