// cli/src/process_table.cpp
#include "process_table.hpp"
#include "text_wrap.hpp"
#include "value_format.hpp"

#include "bettercpu/colors.hpp"

#include <array>
#include <utility>
#include <algorithm>





namespace bettercpu::cli {
namespace {
constexpr int kPidWidth = 7;
constexpr int kUserWidth = 10;
constexpr int kCpuWidth = 7;
constexpr int kMemoryWidth = 8;
constexpr int kStateWidth = 8;
constexpr int kPreferredNameWidth = 16;
constexpr int kMinimumCommandWidth = 40;
constexpr int kMargin = 1;
constexpr int kGap = 2;
constexpr size_t kColumnCount = 6;
constexpr size_t kCpuColumn = 2;
constexpr int kNameOffset = kMargin + kPidWidth + kUserWidth + kCpuWidth + kMemoryWidth + kStateWidth + 5 * kGap;
constexpr int kStackedCommandIndent = kMargin + kPidWidth + kGap;


struct Column {
    std::string title;
    int width;
    bool right_aligned;
};


using Columns = std::array<Column, kColumnCount>;


struct RowText {
    std::array<std::vector<std::string>, kColumnCount> cells;
    std::vector<std::string> command;
};


Columns table_columns(const TableLayout& layout) {
    return Columns{{
        {"PID", kPidWidth, true},
        {"USER", kUserWidth, false},
        {"CPU", kCpuWidth, true},
        {"MEMORY", kMemoryWidth, true},
        {"STATE", kStateWidth, false},
        {"NAME", layout.name_width, false},
    }};
}


size_t sort_column_index(SortColumn column) {
    switch (column) {
        case SortColumn::Pid:
            return 0;
        case SortColumn::Cpu:
            return kCpuColumn;
        case SortColumn::Memory:
            return 3;
        case SortColumn::Name:
        default:
            return 5;
    }
}


std::vector<std::string> command_lines(const std::string& command, const TableLayout& layout) {
    size_t width = static_cast<size_t>(layout.command_width);

    if (layout.wraps_commands) {
        return wrap_text(command, width);
    }

    if (command.size() <= width) {
        return {command};
    }

    const std::string truncation_mark = "...";


    return {command.substr(0, width - truncation_mark.size()) + truncation_mark};
}


RowText compose_row(const ProcessSample& process, const TableLayout& layout) {
    const std::array<std::string, kColumnCount> values{
        std::to_string(process.pid),
        process.user,
        format_percent(process.cpu_percent),
        format_memory(process.resident_kb),
        describe_state(process.state),
        process.name,
    };
    Columns columns = table_columns(layout);
    RowText row;

    for (size_t index = 0; index < kColumnCount; index++) {
        row.cells[index] = wrap_text(values[index], static_cast<size_t>(columns[index].width));
    }

    row.command = command_lines(process.command, layout);


    return row;
}


size_t column_line_count(const RowText& row) {
    size_t count = 0;

    for (const auto& cell : row.cells) {
        count = std::max(count, cell.size());
    }


    return count;
}


size_t line_count(const RowText& row, const TableLayout& layout) {
    if (layout.stacks_command) {
        return column_line_count(row) + row.command.size();
    }


    return std::max(column_line_count(row), row.command.size());
}


size_t row_height(const ProcessSample& process, const TableLayout& layout) {
    RowText row = compose_row(process, layout);


    return line_count(row, layout);
}


std::string pad_cell(const std::string& text, const Column& column) {
    if (column.right_aligned) {
        return fit_right(text, column.width);
    }


    return fit(text, column.width);
}


std::string columns_text(const RowText& row, const Columns& columns, size_t line, const std::string& cpu_color) {
    std::string text(kMargin, ' ');

    for (size_t index = 0; index < kColumnCount; index++) {
        std::string value;

        if (line < row.cells[index].size()) {
            value = row.cells[index][line];
        }

        std::string cell = pad_cell(value, columns[index]);

        if (index == kCpuColumn && !cpu_color.empty()) {
            cell = cpu_color + cell + CLR_RESET;
        }

        text += cell + std::string(kGap, ' ');
    }


    return text;
}


std::string style_line(const std::string& fixed_part, const std::string& command_part, bool is_focused,
    bool is_kernel_thread, int columns) {
    if (is_focused) {
        return CLR_REVERSE + fit(fixed_part + command_part, columns) + CLR_RESET;
    }

    if (is_kernel_thread) {
        return CLR_DIM + fixed_part + command_part + CLR_RESET;
    }


    return fixed_part + CLR_CYAN + command_part + CLR_RESET;
}


std::vector<std::string> paint_row(const ProcessSample& process, const TableLayout& layout, bool is_focused) {
    RowText row = compose_row(process, layout);
    Columns columns = table_columns(layout);
    size_t column_lines = column_line_count(row);
    size_t total_lines = line_count(row, layout);
    std::string cpu_color;

    // Color codes inside a highlighted or dimmed row would cancel its style halfway through
    if (!is_focused && !process.is_kernel_thread) {
        cpu_color = usage_color(process.cpu_percent);
    }

    std::vector<std::string> lines;

    for (size_t line = 0; line < total_lines; line++) {
        std::string fixed_part;
        std::string command_part;

        if (!layout.stacks_command) {
            fixed_part = columns_text(row, columns, line, cpu_color);

            if (line < row.command.size()) {
                command_part = row.command[line];
            }
        } else if (line < column_lines) {
            fixed_part = columns_text(row, columns, line, cpu_color);
        } else {
            fixed_part = std::string(kStackedCommandIndent, ' ');
            command_part = row.command[line - column_lines];
        }

        lines.push_back(style_line(fixed_part, command_part, is_focused, process.is_kernel_thread, layout.columns));
    }


    return lines;
}


std::string paint_header(const std::string& text, int columns) {
    return CLR_REVERSE CLR_BOLD + fit(text, columns) + CLR_RESET;
}
}


TableLayout table_layout(int columns, bool wraps_commands) {
    TableLayout layout{};
    layout.columns = columns;
    layout.wraps_commands = wraps_commands;
    layout.name_width = kPreferredNameWidth;
    layout.command_width = columns - kNameOffset - kPreferredNameWidth - kGap - kMargin;

    if (layout.command_width < kMinimumCommandWidth) {
        layout.stacks_command = true;
        layout.name_width = std::min(kPreferredNameWidth, columns - kNameOffset - kGap);
        layout.command_width = columns - kStackedCommandIndent - kMargin;
    }


    return layout;
}


std::vector<std::string> table_header(const TableLayout& layout, SortColumn sort_column, SortOrder sort_order) {
    Columns columns = table_columns(layout);
    std::string sort_mark = " v";

    if (sort_order == SortOrder::Ascending) {
        sort_mark = " ^";
    }

    columns[sort_column_index(sort_column)].title += sort_mark;
    std::string titles(kMargin, ' ');

    for (const auto& column : columns) {
        titles += pad_cell(column.title, column) + std::string(kGap, ' ');
    }

    if (!layout.stacks_command) {
        titles += "COMMAND";
    }

    std::vector<std::string> lines{paint_header(titles, layout.columns)};

    if (layout.stacks_command) {
        std::string command_title = std::string(kStackedCommandIndent, ' ') + "COMMAND";
        lines.push_back(paint_header(command_title, layout.columns));
    }


    return lines;
}


size_t first_visible_row(const std::vector<const ProcessSample*>& rows, size_t focused_index, size_t previous_first,
    size_t page_lines, const TableLayout& layout) {
    if (rows.empty()) {
        return 0;
    }

    size_t lowest_first = std::min(previous_first, focused_index);
    size_t first = focused_index;
    size_t used_lines = row_height(*rows[focused_index], layout);

    while (first > lowest_first) {
        size_t height = row_height(*rows[first - 1], layout);

        if (used_lines + height > page_lines) {
            return first;
        }

        first--;
        used_lines += height;
    }

    for (size_t index = focused_index + 1; index < rows.size() && used_lines < page_lines; index++) {
        used_lines += row_height(*rows[index], layout);
    }

    // A resize or a new filter can leave empty space at the bottom, so earlier rows are pulled into view
    while (first > 0) {
        size_t height = row_height(*rows[first - 1], layout);

        if (used_lines + height > page_lines) {
            break;
        }

        first--;
        used_lines += height;
    }


    return first;
}


TableBody table_body(const std::vector<const ProcessSample*>& rows, size_t focused_index, size_t first_row,
    size_t page_lines, const TableLayout& layout) {
    TableBody body{};

    for (size_t index = first_row; index < rows.size() && body.lines.size() < page_lines; index++) {
        bool is_focused = index == focused_index;

        for (auto& line : paint_row(*rows[index], layout, is_focused)) {
            body.lines.push_back(std::move(line));
        }

        body.row_count++;
    }

    if (body.lines.size() > page_lines) {
        body.lines.resize(page_lines);
    }


    return body;
}
}