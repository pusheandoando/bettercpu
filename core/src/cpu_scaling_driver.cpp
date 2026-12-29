// core/src/cpu_scaling_driver.cpp
#include "bettercpu/cpu_scaling_driver.hpp"
#include "bettercpu/sysfs_paths.hpp"

#include <fstream>
#include <algorithm>





namespace bettercpu {
std::vector<std::string> CpuScalingDriver::read_tokens(const std::string& path) const {
    std::vector<std::string> tokens;
    std::ifstream file(path);

    if (!file.is_open()) {
        return tokens;
    }

    std::string token;

    while (file >> token) {
        tokens.push_back(token);
    }


    return tokens;
}


bool CpuScalingDriver::contains_token(const std::vector<std::string>& tokens, const std::string& token) const {
    return std::find(tokens.begin(), tokens.end(), token) != tokens.end();
}


std::string CpuScalingDriver::driver_name(int cpu_id) const {
    std::string path = cpufreq_path(cpu_id, "scaling_driver");
    std::vector<std::string> tokens = read_tokens(path);

    if (tokens.empty()) {
        return "";
    }


    return tokens.front();
}


std::vector<std::string> CpuScalingDriver::available_governors(int cpu_id) const {
    std::string path = cpufreq_path(cpu_id, "scaling_available_governors");


    return read_tokens(path);
}


std::vector<std::string> CpuScalingDriver::available_energy_preferences(int cpu_id) const {
    std::string path = cpufreq_path(cpu_id, "energy_performance_available_preferences");


    return read_tokens(path);
}


bool CpuScalingDriver::supports_energy_preference(int cpu_id) const {
    std::vector<std::string> preferences = available_energy_preferences(cpu_id);


    return !preferences.empty();
}


std::string CpuScalingDriver::select_preferred_governor(int cpu_id) const {
    std::vector<std::string> governors = available_governors(cpu_id);

    if (governors.empty()) {
        return "";
    }

    // On hardware managed P-states the "powersave" governor is the full range one and is the only path where the energy performance preference has any effect
    if (supports_energy_preference(cpu_id) && contains_token(governors, "powersave")) {
        return "powersave";
    }

    if (contains_token(governors, "schedutil")) {
        return "schedutil";
    }

    if (contains_token(governors, "ondemand")) {
        return "ondemand";
    }

    if (contains_token(governors, "conservative")) {
        return "conservative";
    }


    return "";
}


std::vector<std::string> CpuScalingDriver::preference_candidates(EnergyPreference preference) const {
    switch (preference) {
        case EnergyPreference::Performance:
            return {"performance", "balance_performance"};
        case EnergyPreference::BalancePerformance:
            return {"balance_performance", "performance", "default"};
        case EnergyPreference::BalancePower:
            return {"balance_power", "balance_performance", "default"};
        case EnergyPreference::Power:
        default:
            return {"power", "balance_power", "balance_performance"};
    }
}


std::string CpuScalingDriver::resolve_energy_preference(int cpu_id, EnergyPreference preference) const {
    std::vector<std::string> available = available_energy_preferences(cpu_id);

    if (available.empty()) {
        return "";
    }

    for (const auto& candidate : preference_candidates(preference)) {
        if (contains_token(available, candidate)) {
            return candidate;
        }
    }


    return "";
}


int CpuScalingDriver::energy_perf_bias_for(EnergyPreference preference) const {
    switch (preference) {
        case EnergyPreference::Performance:
            return 0;
        case EnergyPreference::BalancePerformance:
            return 4;
        case EnergyPreference::BalancePower:
            return 8;
        case EnergyPreference::Power:
        default:
            return 15;
    }
}
}