// core/include/bettercpu/monitor.hpp
#pragma once

#include "bettercpu/cpu_stat_reader.hpp"
#include "bettercpu/cpu_thermal.hpp"
#include "bettercpu/topology.hpp"

#include <deque>
#include <string>
#include <vector>
#include <cstdint>
#include <optional>
#include <unordered_map>





namespace bettercpu {
enum class MetricStatus {
    Ok,
    NotAvailable,
    Error,
};


struct CpuIdentity {
    std::string model_name;
    std::string architecture;
    int online_cores;
    int total_cores;
    double min_freq_ghz;
    double max_freq_ghz;
    std::optional<uint64_t> cache_size_kb;
};


struct CpuHealthSnapshot {
    double temperature_celsius;
    MetricStatus temperature_status;

    double voltage_volts;
    MetricStatus voltage_status;

    double current_freq_ghz;
    MetricStatus frequency_status;

    bool thermal_throttling_active;
    MetricStatus throttling_status;

    uint64_t hardware_error_count;
    MetricStatus hardware_error_status;

    double frequency_stability_percent;
    MetricStatus frequency_stability_status;

    std::string temperature_trend_label;
    MetricStatus temperature_trend_status;

    int health_score;
    std::string health_status_label;
};


struct CoreUsageSample {
    int cpu_id;
    double usage_percent;
};


struct MonitorSnapshot {
    CpuIdentity identity;
    CpuHealthSnapshot health;
    std::vector<CoreUsageSample> per_core_usage;
    double overall_usage_percent;
};


// Usage is measured over an explicit window: begin_window records the counters and end_window closes the window, so the reported percentages always cover exactly the interval the caller waited, instead of an unknown span between two frames
class Monitor {
public:
    Monitor();
    void begin_window();
    MonitorSnapshot end_window();

private:
    CpuIdentity read_identity(const std::vector<CpuCoreInfo>& cores) const;
    std::string read_model_name() const;
    std::string read_architecture() const;
    std::string read_first_line(const std::string& path) const;
    std::optional<uint64_t> read_cache_size_kb() const;
    double read_hardware_min_freq_ghz(int cpu_id) const;
    double read_hardware_max_freq_ghz(int cpu_id) const;
    double read_current_freq_ghz(int cpu_id) const;
    double read_average_freq_ghz() const;
    std::optional<double> read_temperature_celsius() const;
    std::optional<double> read_voltage_volts() const;
    std::optional<uint64_t> read_throttle_event_count() const;
    std::optional<uint64_t> read_hardware_error_count() const;
    CpuHealthSnapshot build_health_snapshot();
    double compute_frequency_stability_percent();
    std::string compute_temperature_trend_label(double current_temperature);
    int compute_health_score(const CpuHealthSnapshot& health) const;
    std::string health_status_label_for_score(int score) const;

    Topology topology_;
    CpuThermal cpu_thermal_;
    CpuStatReader cpu_stat_reader_;
    std::vector<CpuCoreInfo> online_cores_;
    CpuIdentity identity_;
    std::unordered_map<int, CpuTimeFields> window_start_per_cpu_times_;
    CpuTimeFields window_start_aggregate_times_;
    bool has_window_start_;
    uint64_t previous_throttle_count_;
    bool has_previous_throttle_count_;
    std::deque<double> recent_frequencies_ghz_;
    std::deque<double> recent_temperatures_celsius_;

    static constexpr size_t kHistoryWindowSize = 12;
};
}