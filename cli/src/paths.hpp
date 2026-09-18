// cli/src/paths.hpp
#pragma once





namespace bettercpu::cli {
inline constexpr const char* kStateDirectory = "/var/lib/bettercpu";
inline constexpr const char* kPidFilePath = "/var/lib/bettercpu/bettercpu.pid";
inline constexpr const char* kBackupFilePath = "/var/lib/bettercpu/state_backup.dat";
inline constexpr const char* kSystemdUnitFilePath = "/etc/systemd/system/bettercpu.service";
}