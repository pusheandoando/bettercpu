// cli/src/main.cpp
#include "daemon_commands.hpp"
#include "help_view.hpp"
#include "process_view.hpp"
#include "bettercpu/colors.hpp"

#include <string>
#include <iostream>





namespace {
int run_start_with_arguments(int argc, char* argv[]) {
    bool skip_confirmation = false;
    bool run_in_foreground = false;

    for (int argument_index = 2; argument_index < argc; argument_index++) {
        std::string option(argv[argument_index]);

        if (option == "--yes") {
            skip_confirmation = true;
            continue;
        }

        if (option == "--foreground") {
            run_in_foreground = true;
            continue;
        }

        std::cerr << CLR_LRED "[!!] unknown option '" << option << "' for command 'start'\n" CLR_RESET;
        return 1;
    }


    return bettercpu::cli::run_start_command(skip_confirmation, run_in_foreground);
}
}


int main(int argc, char* argv[]) {
    if (argc < 2) {
        bettercpu::cli::print_help();
        return 1;
    }

    std::string command(argv[1]);

    if (command == "-h" || command == "--help") {
        bettercpu::cli::print_help();
        return 0;
    }
    if (command == "-v" || command == "--version") {
        bettercpu::cli::print_version();
        return 0;
    }
    if (command == "start") {
        return run_start_with_arguments(argc, argv);
    }
    if (command == "stop") {
        return bettercpu::cli::run_stop_command();
    }
    if (command == "status") {
        return bettercpu::cli::run_status_command();
    }
    if (command == "clean") {
        return bettercpu::cli::run_clean_command();
    }
    if (command == "p") {
        if (argc > 2) {
            std::cerr << CLR_LRED "[!!] command 'p' takes no options\n" CLR_RESET;
            return 1;
        }

        return bettercpu::cli::run_process_command();
    }

    std::cerr << CLR_LRED "[!!] unknown command '" << command << "'\n" CLR_RESET;
    bettercpu::cli::print_help();


    return 1;
}