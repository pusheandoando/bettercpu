// cli/src/process_details.cpp
#include "process_details.hpp"
#include "key_hints.hpp"
#include "text_wrap.hpp"
#include "value_format.hpp"

#include "bettercpu/colors.hpp"

#include <utility>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kLabelWidth = 11;
constexpr int kOptionWidth = 26;
constexpr int kTitleRows = 1;
constexpr int kMenuRows = 5;
constexpr int kPidWidth = 7;
constexpr int kCpuWidth = 7;
constexpr int kMemoryWidth = 8;





void append_field(std::vector<std::string>& lines, const char* label, const std::string& value, int columns) {
    size_t value_width = static_cast<size_t>(std::max(columns - kLabelWidth - 2, 1));
    std::string prefix = " " CLR_BOLD + fit(label, kLabelWidth) + CLR_RESET;

    for (const auto& chunk : wrap_text(value, value_width)) {
        lines.push_back(prefix + chunk);
        prefix = std::string(kLabelWidth + 1, ' ');
    }
}


std::string parent_label(const ProcessListModel& model, const ProcessSample& process) {
    std::string label = std::to_string(process.parent_pid);
    const ProcessSample* parent = model.find(process.parent_pid);

    if (parent != nullptr) {
        label += " (" + parent->name + ")";
    }


    return label;
}


std::string member_row(const std::string& pid, const std::string& cpu, const std::string& memory, const std::string& name) {
    return " " + fit_right(pid, kPidWidth) + "  " + fit_right(cpu, kCpuWidth) + "  " + fit_right(memory, kMemoryWidth) + "  " + name;
}


void append_program(std::vector<std::string>& lines, const ProcessListModel& model, const DetailsState& details, int columns) {
    if (details.program.empty()) {
        lines.push_back(fit(" This process is protected and cannot be killed", columns));

        return;
    }

    double total_cpu_percent = 0.0;
    uint64_t total_resident_kb = 0;
    std::vector<std::string> member_lines;

    for (const auto& member : details.program) {
        std::string cpu = "-";
        std::string memory = "-";
        const ProcessSample* sample = model.find(member.pid);

        if (sample != nullptr) {
            cpu = format_percent(sample->cpu_percent);
            memory = format_memory(sample->resident_kb);
            total_cpu_percent += sample->cpu_percent;
            total_resident_kb += sample->resident_kb;
        }

        std::string line = member_row(std::to_string(member.pid), cpu, memory, member.name);

        if (member.pid == details.target.pid) {
            line += "  <- selected";
        }

        member_lines.push_back(fit(line, columns));
    }

    std::string summary = " Whole program: " + format_process_count(details.program.size());
    summary += ", CPU " + format_percent(total_cpu_percent);
    summary += ", memory " + format_memory(total_resident_kb);
    lines.push_back(CLR_BOLD + fit(summary, columns) + CLR_RESET);
    lines.push_back(CLR_DIM + fit(member_row("PID", "CPU", "MEMORY", "NAME"), columns) + CLR_RESET);

    for (auto& line : member_lines) {
        lines.push_back(std::move(line));
    }
}


std::vector<std::string> build_body(const ProcessListModel& model, const DetailsState& details, int columns) {
    const ProcessSample& process = details.target;
    std::vector<std::string> lines{""};

    append_field(lines, "Name", process.name, columns);
    append_field(lines, "PID", std::to_string(process.pid), columns);
    append_field(lines, "Parent", parent_label(model, process), columns);
    append_field(lines, "User", process.user, columns);
    append_field(lines, "State", describe_state(process.state), columns);
    append_field(lines, "CPU", format_percent(process.cpu_percent), columns);
    append_field(lines, "Memory", format_memory(process.resident_kb), columns);
    append_field(lines, "Command", process.command, columns);
    lines.emplace_back();
    append_program(lines, model, details, columns);


    return lines;
}


std::string option_line(const std::string& label, const std::string& description, bool is_selected, int columns) {
    std::string marker = "   ";

    if (is_selected) {
        marker = " > ";
    }

    std::string line = fit(marker + fit(label, kOptionWidth) + description, columns);

    if (is_selected) {
        return CLR_REVERSE + line + CLR_RESET;
    }


    return line;
}


std::vector<std::string> build_menu(const DetailsState& details, bool has_more, int columns) {
    std::string separator(static_cast<size_t>(columns), '-');

    if (has_more) {
        const std::string notice = " PgDn for more ";
        separator.replace(3, notice.size(), notice);
    }

    std::string program_description = "not available";

    if (!details.program.empty()) {
        program_description = format_process_count(details.program.size());
        program_description += ", main PID " + std::to_string(details.program.front().pid);
    }

    std::string process_description = "only PID " + std::to_string(details.target.pid);
    ProcessAction selected = details.selected;


    return {
        CLR_DIM + separator + CLR_RESET,
        option_line("Cancel", "back to the list", selected == ProcessAction::Cancel, columns),
        option_line("Kill this process", process_description, selected == ProcessAction::KillProcess, columns),
        option_line("Kill the whole program", program_description, selected == ProcessAction::KillProgram, columns),
        hint_line({{"Up/Down", "choose"}, {"Enter", "confirm"}, {"Esc", "back"}, {"PgUp/PgDn", "scroll"}}, columns),
    };
}
}


ProcessAction previous_action(ProcessAction action) {
    if (action == ProcessAction::KillProgram) {
        return ProcessAction::KillProcess;
    }


    return ProcessAction::Cancel;
}


ProcessAction next_action(ProcessAction action) {
    if (action == ProcessAction::Cancel) {
        return ProcessAction::KillProcess;
    }


    return ProcessAction::KillProgram;
}


std::vector<std::string> build_details_screen(const ProcessListModel& model, DetailsState& details, TerminalSize size) {
    std::vector<std::string> body = build_body(model, details, size.columns);
    size_t page_lines = static_cast<size_t>(std::max(size.rows - kTitleRows - kMenuRows, 1));
    size_t maximum_offset = 0;

    if (body.size() > page_lines) {
        maximum_offset = body.size() - page_lines;
    }

    details.scroll_offset = std::min(details.scroll_offset, maximum_offset);
    std::vector<std::string> lines{CLR_REVERSE CLR_BOLD + fit(" Process actions", size.columns) + CLR_RESET};
    size_t end = std::min(body.size(), details.scroll_offset + page_lines);

    for (size_t index = details.scroll_offset; index < end; index++) {
        lines.push_back(std::move(body[index]));
    }

    lines.resize(kTitleRows + page_lines);
    bool has_more = details.scroll_offset < maximum_offset;

    for (auto& line : build_menu(details, has_more, size.columns)) {
        lines.push_back(std::move(line));
    }


    return lines;
}
}