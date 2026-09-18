// cli/src/process_view.cpp
#include "process_view.hpp"

#include "help_view.hpp"
#include "root_guard.hpp"

#include "bettercpu/colors.hpp"
#include "bettercpu/process_manager.hpp"
#include "bettercpu/text_table.hpp"

#include <cctype>
#include <string>
#include <vector>
#include <iomanip>
#include <sstream>
#include <utility>
#include <iostream>
#include <exception>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kProcessSampleIntervalMs = 200;
constexpr double kHighUsageThreshold = 80.0;
constexpr double kModerateUsageThreshold = 25.0;


struct ProgramListingRange {
    size_t start;
    size_t end;
};


struct ProcessCommandOptions {
    bool help_requested;
    bool kill_requested;
    bool range_requested;
    bool search_requested;
    std::string kill_token;
    std::string range_token;
    std::string search_text;
};


using IndexedProgram = std::pair<size_t, ProgramGroup>;


std::string format_percent(double value) {
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(1) << value << "%";

    return stream.str();
}


std::string usage_color(double usage_percent) {
    if (usage_percent >= kHighUsageThreshold) {
        return CLR_LRED;
    }

    if (usage_percent >= kModerateUsageThreshold) {
        return CLR_LYELLOW;
    }

    return CLR_LCYAN;
}


std::string to_lowercase(const std::string& text) {
    std::string result = text;
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });

    return result;
}


bool is_all_digits(const std::string& token) {
    if (token.empty()) {
        return false;
    }

    for (char character : token) {
        if (!std::isdigit(static_cast<unsigned char>(character))) {
            return false;
        }
    }

    return true;
}


bool parse_program_id(const std::string& token, size_t& program_id) {
    if (!is_all_digits(token)) {
        return false;
    }

    try {
        program_id = static_cast<size_t>(std::stoul(token));
    } catch (const std::exception&) {
        return false;
    }

    return true;
}


bool parse_process_id(const std::string& token, size_t& program_id, size_t& process_id) {
    size_t separator_position = token.find('p');

    if (separator_position == std::string::npos || separator_position == 0 || separator_position == token.size() - 1) {
        return false;
    }

    std::string program_token = token.substr(0, separator_position);
    std::string process_token = token.substr(separator_position + 1);

    if (!is_all_digits(program_token) || !is_all_digits(process_token)) {
        return false;
    }

    try {
        program_id = static_cast<size_t>(std::stoul(program_token));
        process_id = static_cast<size_t>(std::stoul(process_token));
    } catch (const std::exception&) {
        return false;
    }

    return true;
}


bool parse_listing_range(const std::string& token, ProgramListingRange& range) {
    size_t separator_position = token.find(':');

    if (separator_position == std::string::npos || separator_position == 0 || separator_position == token.size() - 1) {
        return false;
    }

    std::string start_token = token.substr(0, separator_position);
    std::string end_token = token.substr(separator_position + 1);

    if (!is_all_digits(start_token) || !is_all_digits(end_token)) {
        return false;
    }

    size_t start_value = 0;
    size_t end_value = 0;

    try {
        start_value = static_cast<size_t>(std::stoul(start_token));
        end_value = static_cast<size_t>(std::stoul(end_token));
    } catch (const std::exception&) {
        return false;
    }

    if (start_value > end_value) {
        return false;
    }

    range.start = start_value;
    range.end = end_value;

    return true;
}


std::string process_kill_token(size_t program_id, size_t process_id) {
    return std::to_string(program_id) + "p" + std::to_string(process_id);
}


std::vector<IndexedProgram> index_programs(std::vector<ProgramGroup> programs) {
    std::vector<IndexedProgram> indexed_programs;

    for (size_t program_index = 0; program_index < programs.size(); program_index++) {
        indexed_programs.emplace_back(program_index, std::move(programs[program_index]));
    }

    return indexed_programs;
}


std::vector<IndexedProgram> filter_programs(std::vector<IndexedProgram> indexed_programs,
    const ProgramListingRange* range, const std::string* search_filter) {
    std::vector<IndexedProgram> filtered_programs;
    std::string needle = search_filter != nullptr ? to_lowercase(*search_filter) : std::string();

    for (auto& indexed_program : indexed_programs) {
        size_t program_id = indexed_program.first;

        if (range != nullptr && (program_id < range->start || program_id > range->end)) {
            continue;
        }

        if (search_filter != nullptr && to_lowercase(indexed_program.second.name).find(needle) == std::string::npos) {
            continue;
        }

        filtered_programs.push_back(std::move(indexed_program));
    }

    return filtered_programs;
}





// Program rows and process rows share one table so every column keeps a single width across the whole listing, which is what makes the nesting readable
TextTable build_listing_table(const std::vector<IndexedProgram>& indexed_programs) {
    std::vector<TableColumn> columns;
    columns.push_back(TableColumn{"ID", ColumnAlignment::Left, 0});
    columns.push_back(TableColumn{"NAME", ColumnAlignment::Left, 2});
    columns.push_back(TableColumn{"PID", ColumnAlignment::Right, 2});
    columns.push_back(TableColumn{"CPU%", ColumnAlignment::Right, 2});

    TextTable table(std::move(columns));
    bool is_first_program = true;

    for (const auto& indexed_program : indexed_programs) {
        if (!is_first_program) {
            table.add_blank_row();
        }

        is_first_program = false;

        size_t program_id = indexed_program.first;
        const ProgramGroup& program = indexed_program.second;

        table.add_row({
            TableCell{"[" + std::to_string(program_id) + "]", CLR_LGREEN},
            TableCell{program.name, CLR_LGREEN},
            TableCell{"-", CLR_WHITE},
            TableCell{format_percent(program.total_cpu_percent), usage_color(program.total_cpu_percent)},
        });

        for (size_t process_index = 0; process_index < program.processes.size(); process_index++) {
            const ProcessSample& process = program.processes[process_index];

            table.add_row({
                TableCell{"  " + process_kill_token(program_id, process_index), CLR_CYAN},
                TableCell{process.name, CLR_WHITE},
                TableCell{std::to_string(process.pid), CLR_WHITE},
                TableCell{format_percent(process.cpu_percent), usage_color(process.cpu_percent)},
            });
        }
    }

    return table;
}


void print_program_listing(const ProgramListingRange* range, const std::string* search_filter) {
    ProcessManager process_manager;
    std::vector<IndexedProgram> indexed_programs = filter_programs(
        index_programs(process_manager.collect_programs(kProcessSampleIntervalMs)), range, search_filter);

    if (indexed_programs.empty()) {
        std::cout << CLR_YELLOW "[!!] no programs matched the requested filters\n" CLR_RESET;
        return;
    }

    for (const auto& line : build_listing_table(indexed_programs).render()) {
        std::cout << line << "\n";
    }
}


bool resolve_target_by_name(const std::vector<ProgramGroup>& programs, const std::string& name_token,
    size_t& program_id, size_t& process_id, bool& matched_program) {
    for (size_t candidate_program_id = 0; candidate_program_id < programs.size(); candidate_program_id++) {
        const ProgramGroup& program = programs[candidate_program_id];

        if (program.name == name_token) {
            program_id = candidate_program_id;
            matched_program = true;
            return true;
        }

        for (size_t candidate_process_id = 0; candidate_process_id < program.processes.size(); candidate_process_id++) {
            if (program.processes[candidate_process_id].name == name_token) {
                program_id = candidate_program_id;
                process_id = candidate_process_id;
                matched_program = false;
                return true;
            }
        }
    }

    return false;
}


int kill_program_by_id(const ProcessManager& process_manager, const std::vector<ProgramGroup>& programs, size_t program_id) {
    if (program_id >= programs.size()) {
        std::cerr << CLR_LRED "[!!] no program found with id '" << program_id << "'\n" CLR_RESET;
        return 1;
    }

    if (!process_manager.kill_program(programs[program_id])) {
        std::cerr << CLR_LRED "[!!] could not terminate every process of the requested program\n" CLR_RESET;
        return 1;
    }

    std::cout << CLR_LGREEN "[OK] program terminated\n" CLR_RESET;

    return 0;
}


int kill_process_by_id(const ProcessManager& process_manager, const std::vector<ProgramGroup>& programs,
    size_t program_id, size_t process_id) {
    if (program_id >= programs.size() || process_id >= programs[program_id].processes.size()) {
        std::cerr << CLR_LRED "[!!] no process found with id '" << process_kill_token(program_id, process_id) << "'\n" CLR_RESET;
        return 1;
    }

    if (!process_manager.kill_process(programs[program_id].processes[process_id].pid)) {
        std::cerr << CLR_LRED "[!!] could not terminate the requested process\n" CLR_RESET;
        return 1;
    }

    std::cout << CLR_LGREEN "[OK] process terminated\n" CLR_RESET;

    return 0;
}


int run_kill_command(const std::string& id_token) {
    ProcessManager process_manager;
    std::vector<ProgramGroup> programs = process_manager.collect_programs(kProcessSampleIntervalMs);
    size_t program_id = 0;
    size_t process_id = 0;

    if (parse_process_id(id_token, program_id, process_id)) {
        return kill_process_by_id(process_manager, programs, program_id, process_id);
    }

    if (parse_program_id(id_token, program_id)) {
        return kill_program_by_id(process_manager, programs, program_id);
    }

    bool matched_program = false;

    if (resolve_target_by_name(programs, id_token, program_id, process_id, matched_program)) {
        if (matched_program) {
            return kill_program_by_id(process_manager, programs, program_id);
        }

        return kill_process_by_id(process_manager, programs, program_id, process_id);
    }

    std::cerr << CLR_LRED "[!!] invalid id '" << id_token << "', expected format N, NpM, or an exact process name\n" CLR_RESET;

    return 1;
}


bool parse_command_options(int argc, char* argv[], ProcessCommandOptions& options) {
    for (int argument_index = 2; argument_index < argc; argument_index++) {
        std::string option(argv[argument_index]);

        if (option == "-h" || option == "--help") {
            options.help_requested = true;
            continue;
        }

        if (option == "-l" || option == "--list") {
            continue;
        }

        if (option == "-k" || option == "--kill") {
            if (argument_index + 1 >= argc) {
                std::cerr << CLR_LRED "[!!] missing id argument for " << option << "\n" CLR_RESET;
                return false;
            }

            options.kill_requested = true;
            options.kill_token = argv[++argument_index];
            continue;
        }

        if (option == "-r" || option == "--range") {
            if (argument_index + 1 >= argc) {
                std::cerr << CLR_LRED "[!!] missing range argument for " << option << "\n" CLR_RESET;
                return false;
            }

            options.range_requested = true;
            options.range_token = argv[++argument_index];
            continue;
        }

        if (option == "-s" || option == "--search") {
            if (argument_index + 1 >= argc) {
                std::cerr << CLR_LRED "[!!] missing search argument for " << option << "\n" CLR_RESET;
                return false;
            }

            options.search_requested = true;
            options.search_text = argv[++argument_index];
            continue;
        }

        std::cerr << CLR_LRED "[!!] unknown option '" << option << "' for command 'p'\n" CLR_RESET;
        return false;
    }

    return true;
}
}


int run_process_command(int argc, char* argv[]) {
    ProcessCommandOptions options{};

    if (!parse_command_options(argc, argv, options)) {
        return 1;
    }

    if (options.help_requested) {
        print_process_help();
        return 0;
    }

    if (!require_root()) {
        return 1;
    }

    if (options.kill_requested) {
        return run_kill_command(options.kill_token);
    }

    ProgramListingRange range{};

    if (options.range_requested && !parse_listing_range(options.range_token, range)) {
        std::cerr << CLR_LRED "[!!] invalid range '" << options.range_token << "', expected format START:END\n" CLR_RESET;
        return 1;
    }

    print_program_listing(options.range_requested ? &range : nullptr, options.search_requested ? &options.search_text : nullptr);

    return 0;
}
}