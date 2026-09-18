// core/src/policy_engine.cpp
#include "bettercpu/policy_engine.hpp"

#include <thread>
#include <algorithm>





namespace bettercpu {
namespace {
constexpr int64_t kThermalPassiveMillidegrees = 85000;
constexpr int64_t kThermalCriticalMillidegrees = 95000;
constexpr int64_t kThermalRecoveryMillidegrees = 75000;
constexpr uint64_t kThermalFloorPercent = 60;
constexpr uint64_t kKyberReadLatencyNs = 2000000;
constexpr uint64_t kKyberWriteLatencyNs = 10000000;
constexpr double kIdleLoadThreshold = 0.03;
constexpr double kModerateLoadThreshold = 0.25;
constexpr double kHeavyLoadThreshold = 0.60;
constexpr double kCoreLightUsageThreshold = 0.25;
constexpr double kCoreBusyUsageThreshold = 0.60;
constexpr double kCoreSaturatedUsageThreshold = 0.85;
constexpr double kElasticityMarginalThreshold = 0.35;
constexpr double kElasticityHighThreshold = 0.60;
constexpr double kCpuPressureHeavyThreshold = 20.0;
constexpr double kCriticalMemoryAvg10Threshold = 60.0;
constexpr double kCriticalMemoryAvg60Threshold = 30.0;
constexpr int kCriticalMemoryTicksBeforeAction = 5;
constexpr int kMemoryActionCooldownMs = 60000;
constexpr int kMemoryConsumerScanLimit = 16;
constexpr int kResponsivenessHoldMs = 4000;
constexpr int kDeepPowerSaveIdleTicks = 8;
constexpr int kReclaimVfsCachePressure = 150;
constexpr int kReclaimDirtyRatio = 10;
constexpr int kReclaimDirtyBackgroundRatio = 5;
constexpr int64_t kIdleUnrestrictedLatencyUs = 0;
constexpr int64_t kIdleShallowLatencyUs = 50;
constexpr int kTickSliceMs = 100;
}


PolicyEngine::PolicyEngine():
    previous_aggregate_times_{},
    responsiveness_deadline_(std::chrono::steady_clock::now()),
    memory_action_deadline_(std::chrono::steady_clock::now()),
    consecutive_idle_ticks_(0),
    consecutive_critical_memory_ticks_(0),
    baseline_vfs_cache_pressure_(100),
    baseline_dirty_ratio_(20),
    baseline_dirty_background_ratio_(10),
    has_memory_baseline_(false),
    memory_reclaim_applied_(false),
    has_previous_tick_(false),
    turbo_enabled_state_(true),
    has_turbo_state_(false),
    stop_requested_(false) {
    cores_ = topology_.discover_cores();
    std::sort(cores_.begin(), cores_.end(), [](const CpuCoreInfo& a, const CpuCoreInfo& b) {
        return a.cpu_id < b.cpu_id;
    });

    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        auto probe = std::make_unique<PerformanceElasticity>();

        if (probe->open_for_cpu(core.cpu_id)) {
            elasticity_probes_[core.cpu_id] = std::move(probe);
        }
    }
}


void PolicyEngine::request_stop() {
    stop_requested_.store(true);
}


void PolicyEngine::cache_energy_preference_support() {
    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        std::array<std::string, 4> values;
        values[static_cast<size_t>(EnergyPreference::Performance)] = scaling_driver_.resolve_energy_preference(core.cpu_id, EnergyPreference::Performance);
        values[static_cast<size_t>(EnergyPreference::BalancePerformance)] = scaling_driver_.resolve_energy_preference(core.cpu_id, EnergyPreference::BalancePerformance);
        values[static_cast<size_t>(EnergyPreference::BalancePower)] = scaling_driver_.resolve_energy_preference(core.cpu_id, EnergyPreference::BalancePower);
        values[static_cast<size_t>(EnergyPreference::Power)] = scaling_driver_.resolve_energy_preference(core.cpu_id, EnergyPreference::Power);
        energy_preference_values_[core.cpu_id] = values;
        energy_perf_bias_supported_[core.cpu_id] = governor_.current_energy_perf_bias(core.cpu_id).has_value();
    }
}


void PolicyEngine::capture_memory_baseline() {
    baseline_vfs_cache_pressure_ = mem_guard_.read_vfs_cache_pressure();
    baseline_dirty_ratio_ = io_storage_.read_dirty_ratio();
    baseline_dirty_background_ratio_ = io_storage_.read_dirty_background_ratio();
    has_memory_baseline_ = true;
    memory_reclaim_applied_ = false;
}


std::string PolicyEngine::preferred_scheduler_for_kind(DiskKind kind) const {
    switch (kind) {
        case DiskKind::Nvme:
            return "none";
        case DiskKind::Hdd:
        case DiskKind::SsdSata:
            return "mq-deadline";
        case DiskKind::Unknown:
        default:
            return "";
    }
}


// The scheduler is a property of the device class, not of the current load. Flipping it at runtime quiesces the request queue on every change, so it is set once
void PolicyEngine::apply_io_scheduler_policy() {
    for (const auto& device_name : io_storage_.list_block_devices()) {
        std::string scheduler_name = preferred_scheduler_for_kind(io_storage_.detect_kind(device_name));

        if (scheduler_name.empty()) {
            continue;
        }

        set_scheduler_if_changed(device_name, scheduler_name);

        // read_lat_nsec and write_lat_nsec only exist while kyber owns the queue
        if (io_storage_.current_scheduler(device_name) == "kyber") {
            io_storage_.set_nvme_latency_target(device_name, kKyberReadLatencyNs, kKyberWriteLatencyNs);
        }
    }
}


void PolicyEngine::apply_initial_state() {
    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        std::string governor_name = scaling_driver_.select_preferred_governor(core.cpu_id);

        if (!governor_name.empty()) {
            set_governor_if_changed(core.cpu_id, governor_name);
        }

        uint64_t hardware_max = governor_.hardware_max_freq_khz(core.cpu_id);
        uint64_t current_max = governor_.current_max_freq_khz(core.cpu_id);
        uint64_t reference_max = hardware_max > 0 ? hardware_max : current_max;

        original_max_freq_khz_[core.cpu_id] = reference_max;
        thermal_ceiling_khz_[core.cpu_id] = reference_max;
        applied_max_freq_khz_[core.cpu_id] = current_max;
        hardware_min_freq_khz_[core.cpu_id] = governor_.hardware_min_freq_khz(core.cpu_id);
    }

    cache_energy_preference_support();
    apply_io_scheduler_policy();
    capture_memory_baseline();
}


void PolicyEngine::set_governor_if_changed(int cpu_id, const std::string& governor_name) {
    auto applied_iterator = applied_governors_.find(cpu_id);

    if (applied_iterator != applied_governors_.end() && applied_iterator->second == governor_name) {
        return;
    }

    if (governor_.set_governor(cpu_id, governor_name)) {
        applied_governors_[cpu_id] = governor_name;
    }
}


void PolicyEngine::set_energy_preference_if_changed(int cpu_id, EnergyPreference preference) {
    auto values_iterator = energy_preference_values_.find(cpu_id);
    std::string preference_value;

    if (values_iterator != energy_preference_values_.end()) {
        preference_value = values_iterator->second[static_cast<size_t>(preference)];
    }

    if (preference_value.empty()) {
        set_energy_perf_bias_if_changed(cpu_id, preference);
        return;
    }

    auto applied_iterator = applied_energy_preferences_.find(cpu_id);

    if (applied_iterator != applied_energy_preferences_.end() && applied_iterator->second == preference_value) {
        return;
    }

    if (governor_.set_epp(cpu_id, preference_value)) {
        applied_energy_preferences_[cpu_id] = preference_value;
    }
}


void PolicyEngine::set_energy_perf_bias_if_changed(int cpu_id, EnergyPreference preference) {
    auto supported_iterator = energy_perf_bias_supported_.find(cpu_id);

    if (supported_iterator == energy_perf_bias_supported_.end() || !supported_iterator->second) {
        return;
    }

    int bias_value = scaling_driver_.energy_perf_bias_for(preference);
    auto applied_iterator = applied_energy_perf_bias_.find(cpu_id);

    if (applied_iterator != applied_energy_perf_bias_.end() && applied_iterator->second == bias_value) {
        return;
    }

    if (governor_.set_energy_perf_bias(cpu_id, bias_value)) {
        applied_energy_perf_bias_[cpu_id] = bias_value;
    }
}


void PolicyEngine::set_scheduler_if_changed(const std::string& device_name, const std::string& scheduler_name) {
    auto applied_iterator = applied_schedulers_.find(device_name);

    if (applied_iterator != applied_schedulers_.end() && applied_iterator->second == scheduler_name) {
        return;
    }

    if (io_storage_.set_scheduler(device_name, scheduler_name)) {
        applied_schedulers_[device_name] = scheduler_name;
    }
}


void PolicyEngine::set_idle_latency_if_changed(int cpu_id, int64_t latency_us) {
    auto applied_iterator = applied_idle_latencies_us_.find(cpu_id);

    if (applied_iterator != applied_idle_latencies_us_.end() && applied_iterator->second == latency_us) {
        return;
    }

    if (cstate_guard_.set_resume_latency_us(cpu_id, latency_us)) {
        applied_idle_latencies_us_[cpu_id] = latency_us;
    }
}


void PolicyEngine::set_turbo_if_changed(bool enabled) {
    if (has_turbo_state_ && turbo_enabled_state_ == enabled) {
        return;
    }

    if (turbo_control_.set_enabled(enabled)) {
        turbo_enabled_state_ = enabled;
        has_turbo_state_ = true;
    }
}


double PolicyEngine::sample_workload_elasticity(int cpu_id) {
    auto probe_iterator = elasticity_probes_.find(cpu_id);

    if (probe_iterator == elasticity_probes_.end()) {
        return 1.0;
    }

    std::optional<PerformanceCounterSample> sample = probe_iterator->second->read_and_reset();

    if (!sample.has_value()) {
        return 1.0;
    }

    return probe_iterator->second->compute_score(sample.value());
}





// Reading the counters resets them, so every consumer of elasticity in a tick has to share this single sample or the later readers see an empty counter group
TickObservation PolicyEngine::observe() {
    TickObservation observation{};
    CpuStatSnapshot stat_snapshot = cpu_stat_reader_.read_snapshot();

    if (has_previous_tick_ && stat_snapshot.aggregate_valid) {
        observation.priority_usage_ratio = cpu_stat_reader_.delta_priority_usage_percent(previous_aggregate_times_, stat_snapshot.aggregate) / 100.0;
    }

    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        CoreRuntimeSample core_sample{};
        core_sample.cpu_id = core.cpu_id;
        core_sample.usage_ratio = 0.0;
        core_sample.elasticity = sample_workload_elasticity(core.cpu_id);

        auto current_iterator = stat_snapshot.per_cpu.find(core.cpu_id);
        auto previous_iterator = previous_per_cpu_times_.find(core.cpu_id);

        if (has_previous_tick_ && current_iterator != stat_snapshot.per_cpu.end() && previous_iterator != previous_per_cpu_times_.end()) {
            core_sample.usage_ratio = cpu_stat_reader_.delta_usage_percent(previous_iterator->second, current_iterator->second) / 100.0;
        }

        observation.peak_core_usage_ratio = std::max(observation.peak_core_usage_ratio, core_sample.usage_ratio);
        observation.cores.push_back(core_sample);
    }

    previous_per_cpu_times_ = stat_snapshot.per_cpu;

    if (stat_snapshot.aggregate_valid) {
        previous_aggregate_times_ = stat_snapshot.aggregate;
    }

    has_previous_tick_ = true;

    observation.memory_pressure = mem_guard_.read_memory_pressure();
    observation.memory_level = mem_guard_.classify(observation.memory_pressure);
    observation.cpu_pressure = pressure_stall_info_.read_cpu_some();

    std::optional<CpuTemperatureReading> temperature = cpu_thermal_.read_package_temperature();
    observation.has_cpu_temperature = temperature.has_value();
    observation.cpu_temperature_millidegrees = temperature.has_value() ? temperature->millidegrees : 0;

    return observation;
}





SystemActivityLevel PolicyEngine::classify_activity(const TickObservation& observation) const {
    if (observation.memory_level == MemoryPressureLevel::Critical) {
        return SystemActivityLevel::Heavy;
    }

    if (observation.priority_usage_ratio > kHeavyLoadThreshold) {
        return SystemActivityLevel::Heavy;
    }

    if (observation.cpu_pressure.valid && observation.cpu_pressure.avg10 > kCpuPressureHeavyThreshold) {
        return SystemActivityLevel::Heavy;
    }

    if (observation.priority_usage_ratio > kModerateLoadThreshold
        || observation.peak_core_usage_ratio > kCoreBusyUsageThreshold
        || observation.memory_level == MemoryPressureLevel::Rising) {
        return SystemActivityLevel::Moderate;
    }

    if (observation.priority_usage_ratio > kIdleLoadThreshold
        || observation.peak_core_usage_ratio > kCoreLightUsageThreshold) {
        return SystemActivityLevel::Light;
    }

    return SystemActivityLevel::Idle;
}





// A long idle interval would delay the reaction to a user coming back by seconds, which is exactly when responsiveness matters most, so the idle poll stays short
int PolicyEngine::compute_sleep_interval_ms(SystemActivityLevel activity_level) const {
    switch (activity_level) {
        case SystemActivityLevel::Heavy:
            return 250;
        case SystemActivityLevel::Moderate:
            return 500;
        case SystemActivityLevel::Light:
            return 750;
        case SystemActivityLevel::Idle:
        default:
            return 1000;
    }
}


void PolicyEngine::update_responsiveness_window(SystemActivityLevel activity_level) {
    if (activity_level == SystemActivityLevel::Idle) {
        consecutive_idle_ticks_++;
        return;
    }

    if (consecutive_idle_ticks_ > 0) {
        responsiveness_deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(kResponsivenessHoldMs);
    }

    consecutive_idle_ticks_ = 0;
}


bool PolicyEngine::is_responsiveness_window_active() const {
    return std::chrono::steady_clock::now() < responsiveness_deadline_;
}


void PolicyEngine::evaluate_thermal_policy(const TickObservation& observation) {
    if (!observation.has_cpu_temperature) {
        return;
    }

    int64_t temperature = observation.cpu_temperature_millidegrees;

    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        auto original_iterator = original_max_freq_khz_.find(core.cpu_id);

        if (original_iterator == original_max_freq_khz_.end() || original_iterator->second == 0) {
            continue;
        }

        uint64_t original_max = original_iterator->second;
        uint64_t floor_khz = (original_max * kThermalFloorPercent) / 100;
        uint64_t hardware_min = hardware_min_freq_khz_[core.cpu_id];

        if (hardware_min > floor_khz) {
            floor_khz = hardware_min;
        }

        if (floor_khz > original_max) {
            floor_khz = original_max;
        }

        uint64_t ceiling = thermal_ceiling_khz_[core.cpu_id];

        if (ceiling == 0) {
            ceiling = original_max;
        }

        if (temperature >= kThermalCriticalMillidegrees) {
            ceiling -= ceiling / 10;
        } else if (temperature >= kThermalPassiveMillidegrees) {
            ceiling -= ceiling / 20;
        } else if (temperature <= kThermalRecoveryMillidegrees) {
            ceiling += original_max / 20;
        }

        if (ceiling < floor_khz) {
            ceiling = floor_khz;
        }

        if (ceiling > original_max) {
            ceiling = original_max;
        }

        thermal_ceiling_khz_[core.cpu_id] = ceiling;
    }

    if (temperature >= kThermalCriticalMillidegrees) {
        set_turbo_if_changed(false);
    } else if (temperature <= kThermalRecoveryMillidegrees) {
        set_turbo_if_changed(true);
    }
}


// Thermal pressure is the only owner of scaling_max_freq. Any other signal is expressed through the energy preference so the hardware can still boost on demand
void PolicyEngine::apply_frequency_ceilings() {
    for (const auto& core : cores_) {
        if (!core.is_online) {
            continue;
        }

        auto ceiling_iterator = thermal_ceiling_khz_.find(core.cpu_id);

        if (ceiling_iterator == thermal_ceiling_khz_.end() || ceiling_iterator->second == 0) {
            continue;
        }

        uint64_t target_max = ceiling_iterator->second;
        auto applied_iterator = applied_max_freq_khz_.find(core.cpu_id);

        if (applied_iterator != applied_max_freq_khz_.end() && applied_iterator->second == target_max) {
            continue;
        }

        if (governor_.set_max_freq_khz(core.cpu_id, target_max)) {
            applied_max_freq_khz_[core.cpu_id] = target_max;
        }
    }
}





EnergyPreference PolicyEngine::target_preference_for_core(const CoreRuntimeSample& core, SystemActivityLevel activity_level) const {
    if (is_responsiveness_window_active()) {
        return EnergyPreference::BalancePerformance;
    }

    if (activity_level == SystemActivityLevel::Idle) {
        if (consecutive_idle_ticks_ >= kDeepPowerSaveIdleTicks) {
            return EnergyPreference::Power;
        }

        return EnergyPreference::BalancePower;
    }

    if (core.usage_ratio >= kCoreSaturatedUsageThreshold && core.elasticity >= kElasticityHighThreshold) {
        return EnergyPreference::Performance;
    }

    if (core.usage_ratio >= kCoreBusyUsageThreshold) {
        return EnergyPreference::BalancePerformance;
    }

    if (core.usage_ratio >= kCoreLightUsageThreshold) {
        if (core.elasticity >= kElasticityMarginalThreshold) {
            return EnergyPreference::BalancePerformance;
        }

        return EnergyPreference::BalancePower;
    }

    if (activity_level == SystemActivityLevel::Heavy || activity_level == SystemActivityLevel::Moderate) {
        return EnergyPreference::BalancePerformance;
    }

    return EnergyPreference::BalancePower;
}


void PolicyEngine::evaluate_energy_preference_policy(const TickObservation& observation, SystemActivityLevel activity_level) {
    for (const auto& core : observation.cores) {
        set_energy_preference_if_changed(core.cpu_id, target_preference_for_core(core, activity_level));
    }
}


void PolicyEngine::evaluate_idle_policy(const TickObservation& observation) {
    bool responsive = is_responsiveness_window_active();

    for (const auto& core : observation.cores) {
        int64_t target_latency_us = kIdleUnrestrictedLatencyUs;

        if (responsive || core.usage_ratio >= kCoreLightUsageThreshold) {
            target_latency_us = kIdleShallowLatencyUs;
        }

        set_idle_latency_if_changed(core.cpu_id, target_latency_us);
    }
}


void PolicyEngine::apply_memory_reclaim_settings() {
    if (memory_reclaim_applied_) {
        return;
    }

    mem_guard_.set_vfs_cache_pressure(kReclaimVfsCachePressure);
    io_storage_.set_dirty_background_ratio(kReclaimDirtyBackgroundRatio);
    io_storage_.set_dirty_ratio(kReclaimDirtyRatio);
    memory_reclaim_applied_ = true;
}


void PolicyEngine::restore_memory_baseline() {
    if (!memory_reclaim_applied_) {
        return;
    }

    mem_guard_.set_vfs_cache_pressure(baseline_vfs_cache_pressure_);
    io_storage_.set_dirty_ratio(baseline_dirty_ratio_);
    io_storage_.set_dirty_background_ratio(baseline_dirty_background_ratio_);
    memory_reclaim_applied_ = false;
}


void PolicyEngine::terminate_largest_reclaimable_consumer() {
    for (const auto& consumer : mem_guard_.top_memory_consumers(kMemoryConsumerScanLimit)) {
        if (mem_guard_.is_protected_process(consumer)) {
            continue;
        }

        if (mem_guard_.request_graceful_termination(consumer.pid)) {
            return;
        }
    }
}


// Pressure stall averages spike on any large file copy, so termination needs a sustained severe reading plus a cooldown before it is allowed to fire at all
void PolicyEngine::evaluate_memory_policy(const TickObservation& observation) {
    if (!has_memory_baseline_) {
        return;
    }

    if (observation.memory_level == MemoryPressureLevel::Healthy) {
        consecutive_critical_memory_ticks_ = 0;
        restore_memory_baseline();
        return;
    }

    apply_memory_reclaim_settings();

    if (observation.memory_level != MemoryPressureLevel::Critical) {
        consecutive_critical_memory_ticks_ = 0;
        return;
    }

    consecutive_critical_memory_ticks_++;

    bool sustained = consecutive_critical_memory_ticks_ >= kCriticalMemoryTicksBeforeAction;
    bool severe = observation.memory_pressure.avg10 >= kCriticalMemoryAvg10Threshold && observation.memory_pressure.avg60 >= kCriticalMemoryAvg60Threshold;
    bool cooldown_elapsed = std::chrono::steady_clock::now() >= memory_action_deadline_;

    if (!sustained || !severe || !cooldown_elapsed) {
        return;
    }

    terminate_largest_reclaimable_consumer();
    memory_action_deadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(kMemoryActionCooldownMs);
    consecutive_critical_memory_ticks_ = 0;
}


void PolicyEngine::sleep_between_ticks(int total_ms) {
    for (int elapsed_ms = 0; elapsed_ms < total_ms && !stop_requested_.load(); elapsed_ms += kTickSliceMs) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kTickSliceMs));
    }
}


void PolicyEngine::tick() {
    TickObservation observation = observe();
    SystemActivityLevel activity_level = classify_activity(observation);

    update_responsiveness_window(activity_level);
    evaluate_thermal_policy(observation);
    apply_frequency_ceilings();
    evaluate_energy_preference_policy(observation, activity_level);
    evaluate_idle_policy(observation);
    evaluate_memory_policy(observation);

    sleep_between_ticks(compute_sleep_interval_ms(activity_level));
}


void PolicyEngine::run() {
    apply_initial_state();

    while (!stop_requested_.load()) {
        tick();
    }
}
}