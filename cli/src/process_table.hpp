// cli/src/process_table.hpp
#pragma once

#include "process_sort.hpp"

#include <string>
#include <vector>
#include <cstddef>





namespace bettercpu::cli {
struct TableLayout {
    int columns;
    int name_width;
    int command_width;
    bool stacks_command;
    bool wraps_commands;
};


struct TableBody {
    std::vector<std::string> lines;
    size_t row_count;
};


TableLayout table_layout(int columns, bool wraps_commands);
std::vector<std::string> table_header(const TableLayout& layout, SortColumn sort_column, SortOrder sort_order);
size_t first_visible_row(const std::vector<const ProcessSample*>& rows, size_t focused_index, size_t previous_first, size_t page_lines, const TableLayout& layout);
TableBody table_body(const std::vector<const ProcessSample*>& rows, size_t focused_index, size_t first_row, size_t page_lines, const TableLayout& layout);
}