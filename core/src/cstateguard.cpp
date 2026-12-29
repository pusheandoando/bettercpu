// core/src/cstateguard.cpp
#include "bettercpu/cstateguard.hpp"
#include "bettercpu/sysfs_paths.hpp"

#include <vector>
#include <fstream>
#include <algorithm>





namespace bettercpu {
namespace {
// The kernel spells "no latency tolerated" as n/a, while 0 means no constraint at all
constexpr int64_t kNoLatencyTolerance = -1;


std::string resume_latency_path(int cpu_id) {
    return power_path(cpu_id, "pm_qos_resume_latency_us");
}
}


std::optional<int64_t> CStateGuard::current_resume_latency_us(int cpu_id) const {
    std::string path = resume_latency_path(cpu_id);
    std::ifstream file(path);

    if (!file.is_open()) {
        return std::nullopt;
    }

    std::string raw_value;
    file >> raw_value;

    if (raw_value == "n/a") {
        return kNoLatencyTolerance;
    }

    if (raw_value.empty()) {
        return std::nullopt;
    }

    try {
        return std::stoll(raw_value);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}


bool CStateGuard::set_resume_latency_us(int cpu_id, int64_t latency_us) const {
    if (latency_us < kNoLatencyTolerance) {
        return false;
    }

    std::string path = resume_latency_path(cpu_id);
    std::ofstream file(path);

    if (!file.is_open()) {
        return false;
    }

    if (latency_us == kNoLatencyTolerance) {
        file << "n/a";
    } else {
        file << latency_us;
    }


    return file.good();
}


// The median exit latency of this machine keeps the cheap states available and rules out the slow ones
std::optional<int64_t> CStateGuard::shallow_latency_limit_us(int cpu_id) const {
    std::vector<int64_t> latencies_us;
    std::string cpuidle_path = "/sys/devices/system/cpu/cpu" + std::to_string(cpu_id) + "/cpuidle/state";

    for (int state_index = 0; ; state_index++) {
        std::string latency_path = cpuidle_path + std::to_string(state_index) + "/latency";
        std::ifstream file(latency_path);
        int64_t latency_us = 0;

        if (!(file >> latency_us)) {
            break;
        }

        if (latency_us > 0) {
            latencies_us.push_back(latency_us);
        }
    }

    if (latencies_us.empty()) {
        return std::nullopt;
    }

    std::sort(latencies_us.begin(), latencies_us.end());


    return latencies_us[(latencies_us.size() - 1) / 2];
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
        return false;
    }


    return set_resume_latency_us(state.cpu_id, state.resume_latency_us.value());
}
}