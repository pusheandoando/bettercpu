// core/include/bettercpu/elasticity.hpp
#pragma once

#include <cstdint>
#include <optional>





namespace bettercpu {
struct PerformanceCounterSample {
    uint64_t cycles;
    uint64_t instructions;
    uint64_t stalled_cycles_backend;
};


class PerformanceElasticity {
public:
    PerformanceElasticity();
    ~PerformanceElasticity();
    PerformanceElasticity(const PerformanceElasticity&) = delete;
    PerformanceElasticity& operator=(const PerformanceElasticity&) = delete;
    bool open_for_cpu(int cpu_id);
    void close();
    std::optional<PerformanceCounterSample> read_and_reset() const;
    double compute_score(const PerformanceCounterSample& sample);

private:
    int cycles_fd_;
    int instructions_fd_;
    int stalled_cycles_backend_fd_;
    double peak_ipc_;
};
}