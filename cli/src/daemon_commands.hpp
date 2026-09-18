// cli/src/daemon_commands.hpp
#pragma once





namespace bettercpu::cli {
int run_start_command(bool skip_confirmation, bool run_in_foreground);
int run_stop_command();
int run_status_command();
int run_clean_command();
}