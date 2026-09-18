// core/src/systemd_persistence.cpp
#include "bettercpu/systemd_persistence.hpp"

#include <cstdlib>
#include <fstream>
#include <filesystem>





namespace bettercpu {
SystemdPersistence::SystemdPersistence(std::string unit_file_path)
    : unit_file_path_(std::move(unit_file_path)) {
}


std::string SystemdPersistence::unit_name() const {
    return std::filesystem::path(unit_file_path_).filename().string();
}


bool SystemdPersistence::install_and_enable(const std::string& executable_path) const {
    std::ofstream unit_file(unit_file_path_);

    if (!unit_file.is_open()) {
        return false;
    }

    unit_file << "[Unit]\n";
    unit_file << "Description=bettercpu adaptive tuning daemon\n";
    unit_file << "After=multi-user.target\n";
    unit_file << "StartLimitIntervalSec=0\n";
    unit_file << "\n";
    unit_file << "[Service]\n";
    unit_file << "Type=simple\n";
    unit_file << "ExecStart=" << executable_path << " start --yes --foreground\n";
    unit_file << "Restart=always\n";
    unit_file << "RestartSec=2\n";
    unit_file << "Nice=10\n";
    unit_file << "OOMScoreAdjust=-500\n";
    unit_file << "KillSignal=SIGTERM\n";
    unit_file << "TimeoutStopSec=30\n";
    unit_file << "\n";
    unit_file << "[Install]\n";
    unit_file << "WantedBy=multi-user.target\n";

    if (!unit_file.good()) {
        return false;
    }

    unit_file.close();

    if (std::system("systemctl daemon-reload") != 0) {
        return false;
    }

    std::string enable_command = "systemctl enable " + unit_name();

    return std::system(enable_command.c_str()) == 0;
}


bool SystemdPersistence::start_unit() const {
    std::string start_command = "systemctl start " + unit_name();

    return std::system(start_command.c_str()) == 0;
}


bool SystemdPersistence::disable() const {
    std::string disable_command = "systemctl disable " + unit_name();

    return std::system(disable_command.c_str()) == 0;
}


bool SystemdPersistence::stop_and_disable() const {
    std::string stop_command = "systemctl stop " + unit_name();
    bool stop_succeeded = std::system(stop_command.c_str()) == 0;

    std::string disable_command = "systemctl disable " + unit_name();
    bool disable_succeeded = std::system(disable_command.c_str()) == 0;

    return stop_succeeded && disable_succeeded;
}


bool SystemdPersistence::remove() const {
    std::system(("systemctl disable " + unit_name()).c_str());
    std::error_code error_code;
    std::filesystem::remove(unit_file_path_, error_code);

    if (error_code) {
        return false;
    }

    return std::system("systemctl daemon-reload") == 0;
}
}