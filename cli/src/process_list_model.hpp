// cli/src/process_list_model.hpp
#pragma once

#include "process_sort.hpp"

#include <string>
#include <vector>
#include <cstddef>
#include <optional>





namespace bettercpu::cli {
class ProcessListModel {
public:
    void update(std::vector<ProcessSample> processes, bool keep_current_order);
    void cycle_sort_column();
    void reverse_sort_order();
    void set_filter(const std::string& filter);
    void move_focus(long long delta);
    void move_to_first();
    void move_to_last();

    const ProcessSample* focused() const;
    const ProcessSample* find(pid_t pid) const;
    const std::vector<const ProcessSample*>& rows() const;

    size_t focused_index() const;
    size_t process_count() const;

    SortColumn sort_column() const;
    SortOrder sort_order() const;

    const std::string& filter() const;


private:
    void restore_previous_order(std::vector<ProcessSample>& processes) const;
    void apply_sort();
    void rebuild_rows();
    void restore_focus();
    void focus_on(size_t index);
    void reset_focus();

    std::vector<ProcessSample> processes_;
    std::vector<const ProcessSample*> rows_;
    std::string filter_;

    SortColumn sort_column_ = SortColumn::Cpu;
    SortOrder sort_order_ = SortOrder::Descending;

    size_t focus_index_ = 0;
    std::optional<pid_t> pinned_pid_;
};
}