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


void add_definition(TextTable& table, const char* command, const char* description) {
    TableCell command_cell{command, CLR_CYAN};
    TableCell description_cell{description, ""};
    table.add_row({command_cell, description_cell});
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
    add_definition(general_table, "bettercpu -h, --help", "Show this help message");
    add_definition(general_table, "bettercpu -v, --version", "Show the installed version");
    print_table(general_table);

    print_section_title("Daemon");
    TextTable daemon_table = make_definition_table();
    add_definition(daemon_table, "sudo bettercpu start", "Start the adaptive tuning daemon");
    add_definition(daemon_table, "sudo bettercpu stop", "Stop the daemon and restore the original settings");
    add_definition(daemon_table, "sudo bettercpu status", "Show whether the daemon is currently active");
    add_definition(daemon_table, "sudo bettercpu clean", "Remove every file bettercpu generated");
    print_table(daemon_table);

    print_section_title("Inspection");
    TextTable inspection_table = make_definition_table();
    add_definition(inspection_table, "sudo bettercpu p", "Open the interactive process manager");
    print_table(inspection_table);

    std::cout << "\n" << CLR_WHITE "Every command except --help and --version requires root." CLR_RESET "\n";
    std::cout << CLR_WHITE "Official repo: " << kRepositoryUrl << CLR_RESET << "\n";
}
}