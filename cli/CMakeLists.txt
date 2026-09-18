# cli/CMakeLists.txt
add_executable(bettercpu
    src/main.cpp
    src/root_guard.cpp
    src/help_view.cpp
    src/process_view.cpp
    src/monitor_view.cpp
    src/daemon_commands.cpp
)
target_link_libraries(bettercpu PRIVATE bettercpu_core)
target_compile_definitions(bettercpu PRIVATE BETTERCPU_VERSION="${BETTERCPU_VERSION_STRING}")
bettercpu_apply_compiler_options(bettercpu)