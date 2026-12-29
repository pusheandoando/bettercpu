// cli/src/process_sort.hpp
#pragma once

#include "bettercpu/process_manager.hpp"

#include <vector>





namespace bettercpu::cli {
enum class SortColumn {
    Cpu,
    Memory,
    Pid,
    Name,
};


enum class SortOrder {
    Ascending,
    Descending,
};


SortColumn next_sort_column(SortColumn column);
SortOrder default_sort_order(SortColumn column);
const char* sort_column_label(SortColumn column);
void sort_processes(std::vector<ProcessSample>& processes, SortColumn column, SortOrder order);
}