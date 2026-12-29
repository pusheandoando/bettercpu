// core/src/memguard.cpp
#include "bettercpu/memguard.hpp"
#include "bettercpu/string_utils.hpp"

#include <array>
#include <cctype>
#include <csignal>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <algorithm>





namespace bettercpu {
namespace {
constexpr std::array<const char*, 27> kProtectedProcessNames = {
    "systemd",
    "systemd-journal",
    "systemd-logind",
    "systemd-udevd",
    "init",
    "xorg",
    "xwayland",
    "sway",
    "i3",
    "gnome-shell",
    "kwin_x11",
    "kwin_wayland",
    "plasmashell",
    "xfwm4",
    "openbox",
    "bspwm",
    "picom",
    "sshd",
    "dbus-daemon",
    "dbus-broker",
    "networkmanager",
    "lightdm",
    "gdm",
    "sddm",
    "agetty",

    "bettercpu",
    "betterconn", // https://github.com/pusheandoando/betterconn
};
}





MemoryPressure MemGuard::read_memory_pressure() const {
    PressureAverages averages = pressure_stall_info_.read_memory_some();
    MemoryPressure pressure{};
    pressure.avg10 = averages.avg10;
    pressure.avg60 = averages.avg60;
    pressure.avg300 = averages.avg300;


    return pressure;
}


MemoryPressureLevel MemGuard::classify(const MemoryPressure& pressure) const {
    if (pressure.avg10 > 20.0) {
        return MemoryPressureLevel::Critical;
    }

    if (pressure.avg10 >= 5.0) {
        return MemoryPressureLevel::Rising;
    }


    return MemoryPressureLevel::Healthy;
}





MemoryUsage MemGuard::read_memory_usage() const {
    std::ifstream file("/proc/meminfo");
    MemoryUsage usage{};
    std::string line;

    while (std::getline(file, line)) {
        std::istringstream stream(line);
        std::string key;
        uint64_t value_kb = 0;
        stream >> key >> value_kb;

        if (key == "MemTotal:") {
            usage.total_kb = value_kb;
        } else if (key == "MemAvailable:") {
            usage.available_kb = value_kb;
        }
    }


    return usage;
}


int MemGuard::read_swappiness() const {
    std::ifstream file("/proc/sys/vm/swappiness");
    int value = 60;

    if (file.is_open()) {
        file >> value;
    }


    return value;
}


int MemGuard::read_vfs_cache_pressure() const {
    std::ifstream file("/proc/sys/vm/vfs_cache_pressure");
    int value = 100;

    if (file.is_open()) {
        file >> value;
    }


    return value;
}


bool MemGuard::set_swappiness(int value) const {
    std::ofstream file("/proc/sys/vm/swappiness");

    if (!file.is_open()) {
        return false;
    }

    file << value;


    return file.good();
}


bool MemGuard::set_vfs_cache_pressure(int value) const {
    std::ofstream file("/proc/sys/vm/vfs_cache_pressure");

    if (!file.is_open()) {
        return false;
    }

    file << value;


    return file.good();
}


std::vector<ProcessMemoryUsage> MemGuard::top_memory_consumers(int limit) const {
    std::vector<ProcessMemoryUsage> results;
    DIR* proc_dir = opendir("/proc");

    if (proc_dir == nullptr) {
        return results;
    }

    struct dirent* entry;

    while ((entry = readdir(proc_dir)) != nullptr) {
        std::string name(entry->d_name);

        if (name.empty() || !std::isdigit(static_cast<unsigned char>(name[0]))) {
            continue;
        }

        std::ifstream status_file("/proc/" + name + "/status");

        if (!status_file.is_open()) {
            continue;
        }

        ProcessMemoryUsage usage{};
        int process_id = std::stoi(name);
        usage.pid = static_cast<pid_t>(process_id);
        usage.rss_kb = 0;
        std::string line;
        bool has_name = false;
        bool has_rss = false;

        while (std::getline(status_file, line)) {
            if (line.rfind("Name:", 0) == 0) {
                std::string raw_name = line.substr(5);
                usage.comm = trim(raw_name);
                has_name = true;
            } else if (line.rfind("VmRSS:", 0) == 0) {
                std::string raw_rss = line.substr(6);
                std::istringstream stream(raw_rss);
                stream >> usage.rss_kb;
                has_rss = true;
            }

            if (has_name && has_rss) {
                break;
            }
        }

        results.push_back(usage);
    }

    closedir(proc_dir);

    std::sort(results.begin(), results.end(), [](const ProcessMemoryUsage& a, const ProcessMemoryUsage& b) {
        return a.rss_kb > b.rss_kb;
    });

    if (static_cast<int>(results.size()) > limit) {
        results.resize(static_cast<size_t>(limit));
    }


    return results;
}


int MemGuard::read_oom_score_adj(pid_t pid) const {
    std::string path = "/proc/" + std::to_string(pid) + "/oom_score_adj";
    std::ifstream file(path);
    int value = 0;

    if (file.is_open()) {
        file >> value;
    }


    return value;
}


// Reclaiming memory must never take down init, kernel threads, OOM protected processes or the owners of the graphical or remote session
bool MemGuard::is_protected_process(const ProcessMemoryUsage& usage) const {
    if (usage.pid <= 1) {
        return true;
    }

    if (usage.rss_kb == 0) {
        return true;
    }

    if (read_oom_score_adj(usage.pid) < 0) {
        return true;
    }

    std::string comm = to_lowercase(usage.comm);

    for (const char* protected_name : kProtectedProcessNames) {
        if (comm == protected_name) {
            return true;
        }
    }


    return false;
}


bool MemGuard::request_graceful_termination(pid_t pid) const {
    return kill(pid, SIGTERM) == 0;
}
}