// core/src/cstateguard.cpp
#include "bettercpu/cstateguard.hpp"

#include <fstream>





namespace bettercpu {
namespace {
std::string resume_latency_path(int cpu_id) {
    return "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/power/pm_qos_resume_latency_us";
}
}


std::optional<int64_t> CStateGuard::current_resume_latency_us(int cpu_id) const {
    std::ifstream file(resume_latency_path(cpu_id));

    if (!file.is_open()) {
        return std::nullopt;
    }

    std::string raw_value;
    file >> raw_value;

    if (raw_value.empty() || raw_value == "n/a") {
        return std::nullopt;
    }

    try {
        return std::stoll(raw_value);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}


bool CStateGuard::set_resume_latency_us(int cpu_id, int64_t latency_us) const {
    if (latency_us < 0) {
        return false;
    }

    std::ofstream file(resume_latency_path(cpu_id));

    if (!file.is_open()) {
        return false;
    }

    file << latency_us;

    return file.good();
}


bool CStateGuard::allow_deepest_states(int cpu_id) const {
    return set_resume_latency_us(cpu_id, 0);
}


bool CStateGuard::restrict_to_shallow_states(int cpu_id, int64_t max_latency_us) const {
    return set_resume_latency_us(cpu_id, max_latency_us);
}





CpuIdleLatencyState CStateGuard::snapshot(int cpu_id) const {
    CpuIdleLatencyState state{};
    state.cpu_id = cpu_id;
    state.resume_latency_us = current_resume_latency_us(cpu_id);

    return state;
}





bool CStateGuard::restore(const CpuIdleLatencyState& state) const {
    if (!state.resume_latency_us.has_value()) {
        return allow_deepest_states(state.cpu_id);
    }

    return set_resume_latency_us(state.cpu_id, state.resume_latency_us.value());
}
}