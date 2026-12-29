// cli/src/daemon_commands.cpp
#include "daemon_commands.hpp"

#include "paths.hpp"
#include "root_guard.hpp"

#include "bettercpu/colors.hpp"
#include "bettercpu/cstateguard.hpp"
#include "bettercpu/daemon_control.hpp"
#include "bettercpu/governor.hpp"
#include "bettercpu/iostorage.hpp"
#include "bettercpu/memguard.hpp"
#include "bettercpu/policy_engine.hpp"
#include "bettercpu/state_backup.hpp"
#include "bettercpu/systemd_persistence.hpp"
#include "bettercpu/topology.hpp"
#include "bettercpu/turbo_control.hpp"

#include <string>
#include <vector>
#include <cstring>
#include <csignal>
#include <optional>
#include <iostream>
#include <filesystem>





namespace bettercpu::cli {
namespace {
constexpr int kStopTimeoutMs = 30000;


PolicyEngine* g_policy_engine = nullptr;


void handle_termination_signal(int) {
    if (g_policy_engine != nullptr) {
        g_policy_engine->request_stop();
    }
}


void install_termination_handlers() {
    struct sigaction action;

    std::memset(&action, 0, sizeof(action));
    action.sa_handler = handle_termination_signal;
    sigaction(SIGTERM, &action, nullptr);
    sigaction(SIGINT, &action, nullptr);
}


std::string executable_path() {
    std::error_code error_code;
    std::filesystem::path resolved_path = std::filesystem::read_symlink("/proc/self/exe", error_code);

    if (error_code) {
        return "/usr/bin/bettercpu";
    }


    return resolved_path.string();
}


bool confirm_start() {
    std::cout << CLR_CYAN "bettercpu will start adaptive tuning for CPU frequency, thermal limits, idle states and memory.\n" CLR_RESET;
    std::cout << CLR_CYAN "Changes apply immediately and every original value is restored on stop.\n" CLR_RESET;
    std::cout << CLR_WHITE "Continue? [y/n]: " CLR_RESET;

    std::string user_response;
    std::getline(std::cin, user_response);


    return user_response == "y" || user_response == "Y";
}





SystemStateBackup capture_current_state(const Governor& governor, const MemGuard& mem_guard,
    const IoStorage& io_storage, const CStateGuard& cstate_guard, const TurboControl& turbo_control,
    const std::vector<CpuCoreInfo>& cores) {
    SystemStateBackup state{};

    for (const auto& core : cores) {
        if (!core.is_online) {
            continue;
        }

        CpuFreqState freq_state = governor.snapshot(core.cpu_id);
        state.cpu_freq_states.push_back(freq_state);
        CpuIdleLatencyState idle_state = cstate_guard.snapshot(core.cpu_id);
        state.idle_resume_latencies_us.emplace_back(idle_state.cpu_id, idle_state.resume_latency_us);
    }

    state.swappiness = mem_guard.read_swappiness();
    state.vfs_cache_pressure = mem_guard.read_vfs_cache_pressure();
    state.dirty_ratio = io_storage.read_dirty_ratio();
    state.dirty_background_ratio = io_storage.read_dirty_background_ratio();
    state.turbo_enabled = turbo_control.is_enabled();

    for (const auto& device_name : io_storage.list_block_devices()) {
        std::string scheduler_name = io_storage.current_scheduler(device_name);
        state.io_schedulers.emplace_back(device_name, scheduler_name);
    }


    return state;
}





void restore_state(const SystemStateBackup& state, const Governor& governor, const MemGuard& mem_guard,
    const IoStorage& io_storage, const CStateGuard& cstate_guard, const TurboControl& turbo_control) {
    for (const auto& cpu_state : state.cpu_freq_states) {
        governor.restore(cpu_state);
    }

    for (const auto& idle_entry : state.idle_resume_latencies_us) {
        CpuIdleLatencyState idle_state{};
        idle_state.cpu_id = idle_entry.first;
        idle_state.resume_latency_us = idle_entry.second;
        cstate_guard.restore(idle_state);
    }

    mem_guard.set_swappiness(state.swappiness);
    mem_guard.set_vfs_cache_pressure(state.vfs_cache_pressure);
    io_storage.set_dirty_background_ratio(state.dirty_background_ratio);
    io_storage.set_dirty_ratio(state.dirty_ratio);

    for (const auto& scheduler_entry : state.io_schedulers) {
        if (scheduler_entry.second.empty()) {
            continue;
        }

        io_storage.set_scheduler(scheduler_entry.first, scheduler_entry.second);
    }

    if (state.turbo_enabled.has_value()) {
        turbo_control.set_enabled(state.turbo_enabled.value());
    }
}


int run_tuning_loop() {
    Topology topology;
    Governor governor;
    MemGuard mem_guard;
    IoStorage io_storage;
    CStateGuard cstate_guard;
    TurboControl turbo_control;
    DaemonControl daemon_control(kPidFilePath);
    StateBackup state_backup(kBackupFilePath);

    // The unit restarts the daemon after any failure, so snapshotting again here would record the already tuned values as if they were the originals
    // A snapshot from a previous boot is replaced because the kernel has reset every value since then
    std::optional<SystemStateBackup> existing_state = state_backup.load();
    bool needs_capture = !existing_state.has_value();

    if (existing_state.has_value() && !existing_state->boot_id.empty()) {
        std::string current_boot_id = StateBackup::current_boot_id();
        needs_capture = existing_state->boot_id != current_boot_id;
    }

    if (needs_capture) {
        std::vector<CpuCoreInfo> cores = topology.discover_cores();
        SystemStateBackup captured_state = capture_current_state(governor, mem_guard, io_storage, cstate_guard, turbo_control, cores);

        if (!state_backup.save(captured_state)) {
            std::cerr << CLR_LRED "[!!] could not save the original system state, aborting\n" CLR_RESET;
            return 1;
        }
    }

    if (!daemon_control.write_pid_file()) {
        std::cerr << CLR_LRED "[!!] could not write the pid file\n" CLR_RESET;
        return 1;
    }

    PolicyEngine policy_engine;
    g_policy_engine = &policy_engine;
    install_termination_handlers();
    policy_engine.run();
    g_policy_engine = nullptr;

    std::optional<SystemStateBackup> saved_state = state_backup.load();

    if (saved_state.has_value()) {
        restore_state(saved_state.value(), governor, mem_guard, io_storage, cstate_guard, turbo_control);
        state_backup.remove();
    }

    daemon_control.remove_pid_file();


    return 0;
}
}


int run_start_command(bool skip_confirmation, bool run_in_foreground) {
    if (!require_root()) {
        return 1;
    }

    DaemonControl daemon_control(kPidFilePath);

    if (daemon_control.is_running()) {
        std::cerr << CLR_LRED "[!!] bettercpu is already running\n" CLR_RESET;
        return 1;
    }

    if (!skip_confirmation && !confirm_start()) {
        std::cout << CLR_YELLOW "[!!] cancelled\n" CLR_RESET;
        return 0;
    }

    std::error_code error_code;
    std::filesystem::create_directories(kStateDirectory, error_code);

    if (error_code) {
        std::cerr << CLR_LRED "[!!] could not create the state directory: " << error_code.message() << "\n" CLR_RESET;
        return 1;
    }

    if (run_in_foreground) {
        return run_tuning_loop();
    }

    // systemd owns the process, so the unit is started instead of forking here and leaving systemd tracking a daemon it did not spawn
    SystemdPersistence persistence(kSystemdUnitFilePath);

    std::string daemon_path = executable_path();

    if (!persistence.install_and_enable(daemon_path)) {
        std::cerr << CLR_LRED "[!!] could not install the systemd service for boot persistence\n" CLR_RESET;
        return 1;
    }

    if (!persistence.start_unit()) {
        std::cerr << CLR_LRED "[!!] could not start the systemd service\n" CLR_RESET;
        return 1;
    }

    std::cout << CLR_LGREEN "[OK] daemon started, applying adaptive tuning\n" CLR_RESET;


    return 0;
}


int run_stop_command() {
    if (!require_root()) {
        return 1;
    }

    DaemonControl daemon_control(kPidFilePath);
    SystemdPersistence persistence(kSystemdUnitFilePath);

    if (!daemon_control.is_running()) {
        persistence.disable();
        std::cerr << CLR_LRED "[!!] bettercpu is not running\n" CLR_RESET;
        return 1;
    }

    persistence.stop_and_disable();

    if (daemon_control.is_running()) {
        daemon_control.send_stop_signal();
    }

    if (!daemon_control.wait_until_stopped(kStopTimeoutMs)) {
        std::cerr << CLR_LRED "[!!] the daemon did not stop in time, original settings may not be restored yet\n" CLR_RESET;
        return 1;
    }

    std::cout << CLR_LGREEN "[OK] daemon stopped, original settings restored\n" CLR_RESET;


    return 0;
}


int run_status_command() {
    if (!require_root()) {
        return 1;
    }

    DaemonControl daemon_control(kPidFilePath);

    if (daemon_control.is_running()) {
        pid_t daemon_pid = daemon_control.read_pid();
        std::cout << CLR_LGREEN "[OK] active (pid " << daemon_pid << ")\n" CLR_RESET;

        return 0;
    }

    std::cout << CLR_LRED "[!!] inactive\n" CLR_RESET;


    return 1;
}


int run_clean_command() {
    if (!require_root()) {
        return 1;
    }

    DaemonControl daemon_control(kPidFilePath);

    if (daemon_control.is_running()) {
        std::cerr << CLR_LRED "[!!] bettercpu is still running, run 'sudo bettercpu stop' and wait until it is inactive\n" CLR_RESET;
        return 1;
    }

    std::error_code error_code;
    std::filesystem::remove_all(kStateDirectory, error_code);

    if (error_code) {
        std::cerr << CLR_LRED "[!!] could not remove the state directory: " << error_code.message() << "\n" CLR_RESET;
        return 1;
    }

    SystemdPersistence persistence(kSystemdUnitFilePath);

    if (!persistence.remove()) {
        std::cerr << CLR_LRED "[!!] could not remove the systemd service\n" CLR_RESET;
        return 1;
    }

    std::cout << CLR_LGREEN "[OK] all generated files removed\n" CLR_RESET;


    return 0;
}
}