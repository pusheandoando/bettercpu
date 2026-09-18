// core/src/daemon_control.cpp
#include "bettercpu/daemon_control.hpp"

#include <csignal>
#include <cstdio>
#include <fstream>
#include <unistd.h>





namespace bettercpu {
namespace {
constexpr int kPollSliceMs = 100;
}


DaemonControl::DaemonControl(std::string pid_file_path)
    : pid_file_path_(std::move(pid_file_path)) {
}


pid_t DaemonControl::read_pid() const {
    std::ifstream file(pid_file_path_);

    if (!file.is_open()) {
        return -1;
    }

    pid_t pid = -1;
    file >> pid;

    return pid;
}


bool DaemonControl::is_running() const {
    pid_t pid = read_pid();

    if (pid <= 0) {
        return false;
    }

    return kill(pid, 0) == 0;
}


bool DaemonControl::write_pid_file() const {
    std::ofstream file(pid_file_path_);

    if (!file.is_open()) {
        return false;
    }

    file << getpid();

    return file.good();
}


bool DaemonControl::remove_pid_file() const {
    return std::remove(pid_file_path_.c_str()) == 0;
}


bool DaemonControl::send_stop_signal() const {
    pid_t pid = read_pid();

    if (pid <= 0) {
        return false;
    }

    return kill(pid, SIGTERM) == 0;
}


bool DaemonControl::wait_until_stopped(int timeout_ms) const {
    for (int elapsed_ms = 0; elapsed_ms < timeout_ms; elapsed_ms += kPollSliceMs) {
        if (!is_running()) {
            return true;
        }

        usleep(static_cast<useconds_t>(kPollSliceMs) * 1000);
    }

    return !is_running();
}
}