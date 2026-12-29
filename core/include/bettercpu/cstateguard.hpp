// core/include/bettercpu/cstateguard.hpp
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>





namespace bettercpu {
struct CpuIdleLatencyState {
    int cpu_id;
    std::optional<int64_t> resume_latency_us;
};


class CStateGuard {
public:
    std::optional<int64_t> current_resume_latency_us(int cpu_id) const;
    std::optional<int64_t> shallow_latency_limit_us(int cpu_id) const;
    bool set_resume_latency_us(int cpu_id, int64_t latency_us) const;
    bool allow_deepest_states(int cpu_id) const;
    bool restrict_to_shallow_states(int cpu_id, int64_t max_latency_us) const;
    CpuIdleLatencyState snapshot(int cpu_id) const;
    bool restore(const CpuIdleLatencyState& state) const;
};
}