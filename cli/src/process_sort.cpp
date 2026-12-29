// cli/src/process_sort.cpp
#include "process_sort.hpp"

#include <tuple>
#include <algorithm>
#include <strings.h>





namespace bettercpu::cli {
namespace {
bool precedes(const ProcessSample& left, const ProcessSample& right, SortColumn column) {
    switch (column) {
        case SortColumn::Cpu:
            return std::tie(left.cpu_percent, left.resident_kb, left.pid) < std::tie(right.cpu_percent, right.resident_kb, right.pid);
        case SortColumn::Memory:
            return std::tie(left.resident_kb, left.pid) < std::tie(right.resident_kb, right.pid);
        case SortColumn::Name: {
            int comparison = strcasecmp(left.name.c_str(), right.name.c_str());

            if (comparison != 0) {
                return comparison < 0;
            }

            return left.pid < right.pid;
        }
        case SortColumn::Pid:
        default:
            return left.pid < right.pid;
    }
}
}


SortColumn next_sort_column(SortColumn column) {
    switch (column) {
        case SortColumn::Cpu:
            return SortColumn::Memory;
        case SortColumn::Memory:
            return SortColumn::Pid;
        case SortColumn::Pid:
            return SortColumn::Name;
        case SortColumn::Name:
        default:
            return SortColumn::Cpu;
    }
}


SortOrder default_sort_order(SortColumn column) {
    if (column == SortColumn::Cpu || column == SortColumn::Memory) {
        return SortOrder::Descending;
    }


    return SortOrder::Ascending;
}


const char* sort_column_label(SortColumn column) {
    switch (column) {
        case SortColumn::Cpu:
            return "CPU";
        case SortColumn::Memory:
            return "memory";
        case SortColumn::Pid:
            return "PID";
        case SortColumn::Name:
        default:
            return "name";
    }
}


void sort_processes(std::vector<ProcessSample>& processes, SortColumn column, SortOrder order) {
    std::sort(processes.begin(), processes.end(), [column, order](const ProcessSample& left, const ProcessSample& right) {
        if (order == SortOrder::Ascending) {
            return precedes(left, right, column);
        }


        return precedes(right, left, column);
    });
}
}