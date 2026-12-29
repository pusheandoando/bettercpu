# core/CMakeLists.txt





add_library(bettercpu_core STATIC
    src/topology.cpp
    src/governor.cpp
    src/iostorage.cpp
    src/memguard.cpp
    src/state_backup.cpp
    src/daemon_control.cpp
    src/policy_engine.cpp
    src/process_manager.cpp
    src/systemd_persistence.cpp
    src/elasticity.cpp
    src/cpu_stat_reader.cpp
    src/cstateguard.cpp
    src/cpu_thermal.cpp
    src/cpu_scaling_driver.cpp
    src/pressure_stall.cpp
    src/turbo_control.cpp
    src/text_table.cpp
    src/power_source.cpp
    src/pressure_trigger.cpp
    src/process_reader.cpp
    src/process_terminator.cpp
    src/string_utils.cpp
    src/sysfs_paths.cpp
)


target_include_directories(bettercpu_core PUBLIC include)
bettercpu_apply_compiler_options(bettercpu_core)