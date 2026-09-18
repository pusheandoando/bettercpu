// core/include/bettercpu/cpu_scaling_driver.hpp
#pragma once

#include <string>
#include <vector>





namespace bettercpu {
enum class EnergyPreference {
    Performance,
    BalancePerformance,
    BalancePower,
    Power,
};


class CpuScalingDriver {
public:
    std::string driver_name(int cpu_id) const;
    std::vector<std::string> available_governors(int cpu_id) const;
    std::vector<std::string> available_energy_preferences(int cpu_id) const;
    bool supports_energy_preference(int cpu_id) const;
    std::string select_preferred_governor(int cpu_id) const;
    std::string resolve_energy_preference(int cpu_id, EnergyPreference preference) const;
    int energy_perf_bias_for(EnergyPreference preference) const;

private:
    std::vector<std::string> read_tokens(const std::string& path) const;
    bool contains_token(const std::vector<std::string>& tokens, const std::string& token) const;
    std::vector<std::string> preference_candidates(EnergyPreference preference) const;
};
}