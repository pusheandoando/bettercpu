// core/include/bettercpu/policy_engine.hpp
#pragma once

#include "bettercpu/cpu_scaling_driver.hpp"
#include "bettercpu/cpu_stat_reader.hpp"
#include "bettercpu/cpu_thermal.hpp"
#include "bettercpu/cstateguard.hpp"
#include "bettercpu/elasticity.hpp"
#include "bettercpu/governor.hpp"
#include "bettercpu/iostorage.hpp"
#include "bettercpu/memguard.hpp"
#include "bettercpu/power_source.hpp"
#include "bettercpu/pressure_stall.hpp"
#include "bettercpu/pressure_trigger.hpp"
#include "bettercpu/topology.hpp"
#include "bettercpu/turbo_control.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>





namespace bettercpu {
enum class SystemActivityLevel {
    Idle,
    Light,
    Moderate,
    Heavy,
};


struct CoreRuntimeSample {
    int cpu_id;
    double usage_ratio;
    double elasticity;
};


struct TickObservation {
    std::vector<CoreRuntimeSample> cores;
    double priority_usage_ratio;
    double peak_core_usage_ratio;
    MemoryPressure memory_pressure;
    MemoryPressureLevel memory_level;
    PressureAverages cpu_pressure;
    bool has_cpu_temperature;
    int64_t cpu_temperature_millidegrees;
};


class PolicyEngine {
public:
    PolicyEngine();
    void run();
    void request_stop();

private:
    void apply_initial_state();
    void apply_io_scheduler_policy();
    void cache_energy_preference_support();
    void capture_memory_baseline();
    void tick();
    void sleep_between_ticks(int total_ms);
    TickObservation observe();
    SystemActivityLevel classify_activity(const TickObservation& observation) const;
    int compute_sleep_interval_ms(SystemActivityLevel activity_level) const;
    void update_responsiveness_window(SystemActivityLevel activity_level);
    bool is_responsiveness_window_active() const;
    void evaluate_thermal_policy(const TickObservation& observation);
    void apply_frequency_ceilings();
    void evaluate_energy_preference_policy(const TickObservation& observation, SystemActivityLevel activity_level);
    void evaluate_idle_policy(const TickObservation& observation);
    void evaluate_memory_policy(const TickObservation& observation);
    void apply_memory_reclaim_settings();
    void restore_memory_baseline();
    void terminate_largest_reclaimable_consumer();
    EnergyPreference target_preference_for_core(const CoreRuntimeSample& core, SystemActivityLevel activity_level) const;
    double sample_workload_elasticity(int cpu_id);
    std::string preferred_scheduler_for_kind(DiskKind kind, const std::vector<std::string>& available_schedulers) const;
    EnergyPreference limit_for_power_source(EnergyPreference preference, const CoreRuntimeSample& core) const;
    void refresh_power_source();
    void set_governor_if_changed(int cpu_id, const std::string& governor_name);
    void set_energy_preference_if_changed(int cpu_id, EnergyPreference preference);
    void set_energy_perf_bias_if_changed(int cpu_id, EnergyPreference preference);
    void set_scheduler_if_changed(const std::string& device_name, const std::string& scheduler_name);
    void set_idle_latency_if_changed(int cpu_id, int64_t latency_us);
    void set_turbo_if_changed(bool enabled);
    CpuThermal cpu_thermal_;
    ThermalLimits thermal_limits_{};
    PowerSource power_source_;
    PressureTrigger cpu_stall_trigger_;
    std::unordered_map<int, uint64_t> thermal_floor_khz_;
    std::unordered_map<int, int64_t> shallow_latency_us_;
    std::chrono::steady_clock::time_point power_check_deadline_{};
    bool on_battery_ = false;
    bool turbo_originally_enabled_ = false;
    Topology topology_;
    Governor governor_;
    CpuScalingDriver scaling_driver_;
    IoStorage io_storage_;
    MemGuard mem_guard_;
    CStateGuard cstate_guard_;
    TurboControl turbo_control_;
    PressureStallInfo pressure_stall_info_;
    CpuStatReader cpu_stat_reader_;
    std::unordered_map<int, std::unique_ptr<PerformanceElasticity>> elasticity_probes_;
    std::vector<CpuCoreInfo> cores_;
    std::unordered_map<int, std::array<std::string, 4>> energy_preference_values_;
    std::unordered_map<int, bool> energy_perf_bias_supported_;
    std::unordered_map<int, uint64_t> original_max_freq_khz_;
    std::unordered_map<int, uint64_t> hardware_min_freq_khz_;
    std::unordered_map<int, uint64_t> thermal_ceiling_khz_;
    std::unordered_map<int, uint64_t> applied_max_freq_khz_;
    std::unordered_map<int, std::string> applied_governors_;
    std::unordered_map<int, std::string> applied_energy_preferences_;
    std::unordered_map<int, int> applied_energy_perf_bias_;
    std::unordered_map<std::string, std::string> applied_schedulers_;
    std::unordered_map<int, int64_t> applied_idle_latencies_us_;
    std::unordered_map<int, CpuTimeFields> previous_per_cpu_times_;
    CpuTimeFields previous_aggregate_times_;
    std::chrono::steady_clock::time_point responsiveness_deadline_;
    std::chrono::steady_clock::time_point memory_action_deadline_;
    int consecutive_idle_ticks_;
    int consecutive_critical_memory_ticks_;
    int baseline_vfs_cache_pressure_;
    int baseline_dirty_ratio_;
    int baseline_dirty_background_ratio_;
    bool has_memory_baseline_;
    bool memory_reclaim_applied_;
    bool has_previous_tick_;
    bool turbo_enabled_state_;
    bool has_turbo_state_;
    std::atomic<bool> stop_requested_;
};
}