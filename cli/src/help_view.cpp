// cli/src/help_view.cpp
#include "help_view.hpp"

#include "bettercpu/colors.hpp"
#include "bettercpu/text_table.hpp"

#include <vector>
#include <iostream>





namespace bettercpu::cli {
namespace {
constexpr const char* kVersion = BETTERCPU_VERSION;
constexpr const char* kRepositoryUrl = "https://github.com/pusheandoando/bettercpu";





TextTable make_definition_table() {
    std::vector<TableColumn> columns;
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 2});
    columns.push_back(TableColumn{"", ColumnAlignment::Left, 3});

    return TextTable(std::move(columns));
}





void print_table(const TextTable& table) {
    for (const auto& line : table.render()) {
        std::cout << line << "\n";
    }
}


void print_section_title(const char* title) {
    std::cout << "\n" << CLR_BOLD << title << CLR_RESET << "\n";
}


TableCell command_cell(const char* text) {
    return TableCell{text, CLR_CYAN};
}


TableCell description_cell(const char* text) {
    return TableCell{text, ""};
}
}


void print_version() {
    std::cout << CLR_LWHITE "bettercpu " CLR_LGREEN << kVersion << CLR_RESET << "\n";
}


void print_help() {
    std::cout << CLR_BOLD CLR_LGREEN "bettercpu " << kVersion << CLR_RESET " - Linux CPU optimizer\n";
    std::cout << CLR_WHITE "Written by Christian (@pusheandoando)" CLR_RESET "\n";

    print_section_title("General");
    TextTable general_table = make_definition_table();
    general_table.add_row({command_cell("bettercpu -h, --help"), description_cell("Show this help message")});
    general_table.add_row({command_cell("bettercpu -v, --version"), description_cell("Show the installed version")});
    print_table(general_table);

    print_section_title("Daemon");
    TextTable daemon_table = make_definition_table();
    daemon_table.add_row({command_cell("sudo bettercpu start"), description_cell("Start the adaptive tuning daemon")});
    daemon_table.add_row({command_cell("sudo bettercpu stop"), description_cell("Stop the daemon and restore the original settings")});
    daemon_table.add_row({command_cell("sudo bettercpu status"), description_cell("Show whether the daemon is currently active")});
    daemon_table.add_row({command_cell("sudo bettercpu clean"), description_cell("Remove every file bettercpu generated")});
    print_table(daemon_table);

    print_section_title("Inspection");
    TextTable inspection_table = make_definition_table();
    inspection_table.add_row({command_cell("sudo bettercpu monitor"), description_cell("Show a live CPU usage and health dashboard")});
    inspection_table.add_row({command_cell("sudo bettercpu p"), description_cell("List running programs and processes by CPU usage")});
    inspection_table.add_row({command_cell("sudo bettercpu p -k <id>"), description_cell("Kill a program or process by id or exact name")});
    inspection_table.add_row({command_cell("bettercpu p -h"), description_cell("Show help for the 'p' command")});
    print_table(inspection_table);

    std::cout << "\n" << CLR_WHITE "Every command except --help and --version requires root." CLR_RESET "\n";
    std::cout << CLR_WHITE "Official repo: " << kRepositoryUrl << CLR_RESET << "\n";
}


void print_process_help() {
    std::cout << CLR_BOLD CLR_LWHITE "bettercpu p" CLR_RESET " - List and manage running programs and processes\n";

    print_section_title("Usage");
    TextTable usage_table = make_definition_table();
    usage_table.add_row({command_cell("sudo bettercpu p"), description_cell("List all programs and processes by CPU usage")});
    usage_table.add_row({command_cell("sudo bettercpu p -l, --list"), description_cell("Same as running the command with no options")});
    usage_table.add_row({command_cell("sudo bettercpu p -k, --kill <id>"), description_cell("Kill a program or process by id or exact name")});
    usage_table.add_row({command_cell("sudo bettercpu p -r, --range <a:b>"), description_cell("Limit the listing to program ids from a to b")});
    usage_table.add_row({command_cell("sudo bettercpu p -s, --search <text>"), description_cell("Keep only programs whose name contains <text>")});
    usage_table.add_row({command_cell("bettercpu p -h, --help"), description_cell("Show this help message")});
    print_table(usage_table);

    print_section_title("Identifiers");
    TextTable identifier_table = make_definition_table();
    identifier_table.add_row({command_cell("0"), description_cell("The whole program listed as [0], including every process")});
    identifier_table.add_row({command_cell("0p1"), description_cell("Only the process shown as 0p1 under program [0]")});
    identifier_table.add_row({command_cell("<name>"), description_cell("The exact program or process name as printed by the listing")});
    print_table(identifier_table);

    std::cout << "\n";
}
}