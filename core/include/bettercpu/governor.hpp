// core/include/bettercpu/governor.hpp
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>





namespace bettercpu {
struct CpuFreqState {
    int cpu_id;
    std::string governor;
    uint64_t min_freq_khz;
    uint64_t max_freq_khz;
    std::optional<std::string> epp_value;
    std::optional<int> energy_perf_bias;
};


class Governor {
public:
    std::string current_governor(int cpu_id) const;
    uint64_t current_max_freq_khz(int cpu_id) const;
    uint64_t current_min_freq_khz(int cpu_id) const;
    uint64_t hardware_max_freq_khz(int cpu_id) const;
    uint64_t hardware_min_freq_khz(int cpu_id) const;
    uint64_t sustainable_floor_khz(int cpu_id) const;
    std::optional<std::string> current_epp(int cpu_id) const;
    std::optional<int> current_energy_perf_bias(int cpu_id) const;
    bool set_governor(int cpu_id, const std::string& governor) const;
    bool set_max_freq_khz(int cpu_id, uint64_t freq_khz) const;
    bool set_min_freq_khz(int cpu_id, uint64_t freq_khz) const;
    bool set_epp(int cpu_id, const std::string& epp_value) const;
    bool set_energy_perf_bias(int cpu_id, int bias_value) const;
    CpuFreqState snapshot(int cpu_id) const;
    bool restore(const CpuFreqState& state) const;
};
}