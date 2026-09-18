// core/src/governor.cpp
#include "bettercpu/governor.hpp"

#include <fstream>
#include <sstream>





namespace bettercpu {
namespace {
std::string cpufreq_path(int cpu_id, const std::string& file) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/cpufreq/" + file;
}


std::string power_path(int cpu_id, const std::string& file) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/power/" + file;
}


bool write_value(const std::string& path, const std::string& value) {
    std::ofstream out(path);

    if (!out.is_open()) {
        return false;
    }

    out << value;

    return out.good();
}


uint64_t read_frequency_khz(const std::string& path) {
    std::ifstream file(path);
    uint64_t freq_khz = 0;

    if (file.is_open()) {
        file >> freq_khz;
    }

    return freq_khz;
}
}


std::string Governor::current_governor(int cpu_id) const {
    std::ifstream file(cpufreq_path(cpu_id, "scaling_governor"));
    std::string governor_name;

    if (file.is_open()) {
        file >> governor_name;
    }

    return governor_name;
}


uint64_t Governor::current_max_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpufreq_path(cpu_id, "scaling_max_freq"));
}


uint64_t Governor::current_min_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpufreq_path(cpu_id, "scaling_min_freq"));
}


uint64_t Governor::hardware_max_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpufreq_path(cpu_id, "cpuinfo_max_freq"));
}


uint64_t Governor::hardware_min_freq_khz(int cpu_id) const {
    return read_frequency_khz(cpufreq_path(cpu_id, "cpuinfo_min_freq"));
}


// The attribute holds a driver defined token such as balance_performance, not a number, so it is kept verbatim for both policy decisions and state restoration
std::optional<std::string> Governor::current_epp(int cpu_id) const {
    std::ifstream file(cpufreq_path(cpu_id, "energy_performance_preference"));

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
    std::ifstream file(power_path(cpu_id, "energy_perf_bias"));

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
    return write_value(cpufreq_path(cpu_id, "scaling_governor"), governor);
}


bool Governor::set_max_freq_khz(int cpu_id, uint64_t freq_khz) const {
    return write_value(cpufreq_path(cpu_id, "scaling_max_freq"), std::to_string(freq_khz));
}


bool Governor::set_min_freq_khz(int cpu_id, uint64_t freq_khz) const {
    return write_value(cpufreq_path(cpu_id, "scaling_min_freq"), std::to_string(freq_khz));
}


bool Governor::set_epp(int cpu_id, const std::string& epp_value) const {
    return write_value(cpufreq_path(cpu_id, "energy_performance_preference"), epp_value);
}


bool Governor::set_energy_perf_bias(int cpu_id, int bias_value) const {
    return write_value(power_path(cpu_id, "energy_perf_bias"), std::to_string(bias_value));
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