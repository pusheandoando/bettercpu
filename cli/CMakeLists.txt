# cli/CMakeLists.txt





add_executable(bettercpu
    src/main.cpp
    src/root_guard.cpp
    src/help_view.cpp
    src/process_view.cpp
    src/daemon_commands.cpp
    src/terminal_session.cpp
    src/key_reader.cpp
    src/key_hints.cpp
    src/process_sort.cpp
    src/process_list_model.cpp
    src/process_screen.cpp
    src/process_details.cpp
    src/process_table.cpp
    src/system_header.cpp
    src/value_format.cpp
    src/text_wrap.cpp
)


target_link_libraries(bettercpu PRIVATE bettercpu_core)
target_compile_definitions(bettercpu PRIVATE BETTERCPU_VERSION="${BETTERCPU_VERSION_STRING}")
bettercpu_apply_compiler_options(bettercpu)