// cli/src/monitor_view.cpp
#include "monitor_view.hpp"

#include "paths.hpp"
#include "root_guard.hpp"

#include "bettercpu/colors.hpp"
#include "bettercpu/daemon_control.hpp"
#include "bettercpu/monitor.hpp"
#include "bettercpu/text_table.hpp"

#include <string>
#include <vector>
#include <cstring>
#include <csignal>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <unistd.h>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kRefreshIntervalMs = 1000;
constexpr int kSleepSliceMs = 100;
constexpr int kUsageBarWidth = 24;
constexpr double kHighUsageThreshold = 80.0;
constexpr double kModerateUsageThreshold = 50.0;


volatile sig_atomic_t g_monitor_stop_requested = 0;


void handle_monitor_interrupt(int) {
    g_monitor_stop_requested = 1;
}


void install_interrupt_handlers() {
    struct sigaction action;

    std::memset(&action, 0, sizeof(action));
    action.sa_handler = handle_monitor_interrupt;
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}


void sleep_refresh_interval() {
    for (int elapsed_ms = 0; elapsed_ms < kRefreshIntervalMs && g_monitor_stop_requested == 0; elapsed_ms += kSleepSliceMs) {
        usleep(static_cast<useconds_t>(kSleepSliceMs) * 1000);
    }
}


std::string format_value(double value, int precision, const std::string& unit) {
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(precision) << value << unit;

    return stream.str();
}


std::string status_color(MetricStatus status) {
    switch (status) {
        case MetricStatus::Ok:
            return CLR_LGREEN;
        case MetricStatus::NotAvailable:
            return CLR_YELLOW;
        case MetricStatus::Error:
        default:
            return CLR_LRED;
    }
}


std::string usage_color(double usage_percent) {
    if (usage_percent >= kHighUsageThreshold) {
        return CLR_LRED;
    }

    if (usage_percent >= kModerateUsageThreshold) {
        return CLR_LYELLOW;
    }

    return CLR_LGREEN;
}


std::string usage_bar(double usage_percent) {
    int filled_cells = static_cast<int>((usage_percent / 100.0) * kUsageBarWidth + 0.5);
    filled_cells = std::clamp(filled_cells, 0, kUsageBarWidth);

    return "[" + std::string(static_cast<size_t>(filled_cells), '#') + std::string(static_cast<size_t>(kUsageBarWidth - filled_cells), '.') + "]";
}


TextTable make_metric_table() {
    std::vector<TableColumn> columns;
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 0});
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 2});

    return TextTable(std::move(columns));
}


void append_table(std::vector<std::string>& lines, const TextTable& table) {
    for (const auto& line : table.render()) {
        lines.push_back(line);
    }
}


void append_section_title(std::vector<std::string>& lines, const char* title) {
    lines.push_back("");
    lines.push_back(std::string(CLR_BOLD) + title + CLR_RESET);
}


std::string metric_value(MetricStatus status, const std::string& value) {
    if (status != MetricStatus::Ok) {
        return "N/A";
    }

    return value;
}


void append_identity_lines(std::vector<std::string>& lines, const CpuIdentity& identity) {
    lines.push_back(std::string(CLR_BOLD) + CLR_LGREEN + "bettercpu monitor" + CLR_RESET + " - " + CLR_LWHITE + identity.model_name + CLR_RESET + " (" + identity.architecture + ")");

    std::string cache_value = identity.cache_size_kb.has_value()
        ? format_value(static_cast<double>(identity.cache_size_kb.value()) / 1024.0, 0, " MB")
        : std::string("N/A");

    lines.push_back(std::to_string(identity.online_cores) + "/" + std::to_string(identity.total_cores)
        + " cores online   min " + format_value(identity.min_freq_ghz, 2, " GHz")
        + "   max " + format_value(identity.max_freq_ghz, 2, " GHz")
        + "   cache " + cache_value);
}


void append_health_lines(std::vector<std::string>& lines, const CpuHealthSnapshot& health) {
    append_section_title(lines, "HEALTH");
    TextTable table = make_metric_table();

    table.add_row({
        TableCell{"temp", CLR_LWHITE},
        TableCell{metric_value(health.temperature_status, format_value(health.temperature_celsius, 0, " C")), status_color(health.temperature_status)},
    });
    table.add_row({
        TableCell{"voltage", CLR_LWHITE},
        TableCell{metric_value(health.voltage_status, format_value(health.voltage_volts, 2, " V")), status_color(health.voltage_status)},
    });
    table.add_row({
        TableCell{"freq", CLR_LWHITE},
        TableCell{metric_value(health.frequency_status, format_value(health.current_freq_ghz, 2, " GHz")), status_color(health.frequency_status)},
    });
    table.add_row({
        TableCell{"throttle", CLR_LWHITE},
        TableCell{metric_value(health.throttling_status, health.thermal_throttling_active ? "yes" : "no"), status_color(health.throttling_status)},
    });
    table.add_row({
        TableCell{"hw_errors", CLR_LWHITE},
        TableCell{metric_value(health.hardware_error_status, std::to_string(health.hardware_error_count)), status_color(health.hardware_error_status)},
    });
    table.add_row({
        TableCell{"stability", CLR_LWHITE},
        TableCell{metric_value(health.frequency_stability_status, format_value(health.frequency_stability_percent, 1, "%")), status_color(health.frequency_stability_status)},
    });
    table.add_row({
        TableCell{"temp_trend", CLR_LWHITE},
        TableCell{health.temperature_trend_label, status_color(health.temperature_trend_status)},
    });
    table.add_row({
        TableCell{"health", CLR_LWHITE},
        TableCell{std::to_string(health.health_score) + "/100 " + health.health_status_label, CLR_LCYAN},
    });

    append_table(lines, table);
}


void append_core_lines(std::vector<std::string>& lines, const std::vector<CoreUsageSample>& per_core_usage) {
    append_section_title(lines, "CORES");

    std::vector<TableColumn> columns;
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 0});
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 2});
    columns.push_back(TableColumn{"", ColumnAlignment::Right, 2});

    TextTable table(std::move(columns));

    for (const auto& core_usage : per_core_usage) {
        table.add_row({
            TableCell{"cpu" + std::to_string(core_usage.cpu_id), CLR_LWHITE},
            TableCell{usage_bar(core_usage.usage_percent), usage_color(core_usage.usage_percent)},
            TableCell{format_value(core_usage.usage_percent, 1, "%"), usage_color(core_usage.usage_percent)},
        });
    }

    append_table(lines, table);
}


void append_total_lines(std::vector<std::string>& lines, const MonitorSnapshot& snapshot, bool daemon_active) {
    append_section_title(lines, "TOTAL");

    std::vector<TableColumn> columns;
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 0});
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 2});
    columns.push_back(TableColumn{"", ColumnAlignment::Right, 2});

    TextTable table(std::move(columns));
    const CpuHealthSnapshot& health = snapshot.health;

    table.add_row({
        TableCell{"usage", CLR_LWHITE},
        TableCell{usage_bar(snapshot.overall_usage_percent), usage_color(snapshot.overall_usage_percent)},
        TableCell{format_value(snapshot.overall_usage_percent, 1, "%"), usage_color(snapshot.overall_usage_percent)},
    });
    table.add_row({
        TableCell{"freq", CLR_LWHITE},
        TableCell{"", ""},
        TableCell{metric_value(health.frequency_status, format_value(health.current_freq_ghz, 2, " GHz")), CLR_LCYAN},
    });
    table.add_row({
        TableCell{"temp", CLR_LWHITE},
        TableCell{"", ""},
        TableCell{metric_value(health.temperature_status, format_value(health.temperature_celsius, 0, " C")), CLR_LCYAN},
    });
    table.add_row({
        TableCell{"daemon", CLR_LWHITE},
        TableCell{"", ""},
        TableCell{daemon_active ? "active" : "inactive", daemon_active ? CLR_LGREEN : CLR_LRED},
    });

    append_table(lines, table);
}


std::vector<std::string> build_frame_lines(const MonitorSnapshot& snapshot, bool daemon_active) {
    std::vector<std::string> lines;
    append_identity_lines(lines, snapshot.identity);
    append_health_lines(lines, snapshot.health);
    append_core_lines(lines, snapshot.per_core_usage);
    append_total_lines(lines, snapshot, daemon_active);

    return lines;
}


void render_frame(const std::vector<std::string>& lines) {
    std::cout << "\033[H";

    for (const auto& line : lines) {
        std::cout << "\033[2K" << line << "\n";
    }

    std::cout << "\033[0J";
    std::cout.flush();
}
}


int run_monitor_command() {
    if (!require_root()) {
        return 1;
    }

    install_interrupt_handlers();

    Monitor monitor;
    DaemonControl daemon_control(kPidFilePath);

    std::cout << "\033[?25l\033[2J\033[H";
    std::cout << CLR_WHITE "sampling..." CLR_RESET "\n";
    std::cout.flush();

    while (g_monitor_stop_requested == 0) {
        monitor.begin_window();
        sleep_refresh_interval();

        if (g_monitor_stop_requested != 0) {
            break;
        }

        render_frame(build_frame_lines(monitor.end_window(), daemon_control.is_running()));
    }

    std::cout << "\033[?25h";
    std::cout.flush();

    return 0;
}
}