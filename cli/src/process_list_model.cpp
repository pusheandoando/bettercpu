// cli/src/process_list_model.cpp
#include "process_list_model.hpp"

#include "bettercpu/string_utils.hpp"

#include <utility>
#include <algorithm>
#include <unordered_map>





namespace bettercpu::cli {
namespace {
bool matches_text(const ProcessSample& process, const std::string& needle) {
    if (std::to_string(process.pid) == needle) {
        return true;
    }

    std::string name = to_lowercase(process.name);

    if (name.find(needle) != std::string::npos) {
        return true;
    }

    std::string command = to_lowercase(process.command);


    return command.find(needle) != std::string::npos;
}
}


void ProcessListModel::update(std::vector<ProcessSample> processes, bool keep_current_order) {
    if (keep_current_order) {
        restore_previous_order(processes);
    } else {
        sort_processes(processes, sort_column_, sort_order_);
    }

    processes_ = std::move(processes);
    rebuild_rows();
}


void ProcessListModel::cycle_sort_column() {
    sort_column_ = next_sort_column(sort_column_);
    sort_order_ = default_sort_order(sort_column_);
    apply_sort();
}


void ProcessListModel::reverse_sort_order() {
    if (sort_order_ == SortOrder::Descending) {
        sort_order_ = SortOrder::Ascending;
    } else {
        sort_order_ = SortOrder::Descending;
    }

    apply_sort();
}


void ProcessListModel::set_filter(const std::string& filter) {
    filter_ = filter;
    reset_focus();
    rebuild_rows();
}


void ProcessListModel::move_focus(long long delta) {
    if (rows_.empty()) {
        return;
    }

    long long last = static_cast<long long>(rows_.size()) - 1;
    long long requested = static_cast<long long>(focus_index_) + delta;
    long long target = std::clamp(requested, 0LL, last);
    focus_on(static_cast<size_t>(target));
}


void ProcessListModel::move_to_first() {
    move_focus(-static_cast<long long>(rows_.size()));
}


void ProcessListModel::move_to_last() {
    move_focus(static_cast<long long>(rows_.size()));
}


const ProcessSample* ProcessListModel::focused() const {
    if (focus_index_ >= rows_.size()) {
        return nullptr;
    }


    return rows_[focus_index_];
}


const ProcessSample* ProcessListModel::find(pid_t pid) const {
    for (const auto& process : processes_) {
        if (process.pid == pid) {
            return &process;
        }
    }


    return nullptr;
}


const std::vector<const ProcessSample*>& ProcessListModel::rows() const {
    return rows_;
}


size_t ProcessListModel::focused_index() const {
    return focus_index_;
}


size_t ProcessListModel::process_count() const {
    return processes_.size();
}


SortColumn ProcessListModel::sort_column() const {
    return sort_column_;
}


SortOrder ProcessListModel::sort_order() const {
    return sort_order_;
}


const std::string& ProcessListModel::filter() const {
    return filter_;
}





void ProcessListModel::restore_previous_order(std::vector<ProcessSample>& processes) const {
    std::unordered_map<pid_t, size_t> previous_positions;

    for (const auto& process : processes_) {
        previous_positions.emplace(process.pid, previous_positions.size());
    }

    auto position_of = [&previous_positions](const ProcessSample& process) {
        auto found = previous_positions.find(process.pid);

        if (found == previous_positions.end()) {
            return previous_positions.size();
        }


        return found->second;
    };

    std::stable_sort(processes.begin(), processes.end(), [&position_of](const ProcessSample& a, const ProcessSample& b) {
        return position_of(a) < position_of(b);
    });
}


void ProcessListModel::apply_sort() {
    sort_processes(processes_, sort_column_, sort_order_);
    reset_focus();
    rebuild_rows();
}


void ProcessListModel::rebuild_rows() {
    const std::string needle = to_lowercase(filter_);
    rows_.clear();

    for (const auto& process : processes_) {
        if (needle.empty() || matches_text(process, needle)) {
            rows_.push_back(&process);
        }
    }

    restore_focus();
}


void ProcessListModel::restore_focus() {
    if (pinned_pid_.has_value()) {
        for (size_t index = 0; index < rows_.size(); index++) {
            if (rows_[index]->pid == pinned_pid_.value()) {
                focus_index_ = index;

                return;
            }
        }
    }

    if (rows_.empty()) {
        reset_focus();

        return;
    }

    size_t clamped_index = std::min(focus_index_, rows_.size() - 1);
    focus_on(clamped_index);
}


// The first row stays on whatever ranks first, any other row follows the chosen process while the list reorders
void ProcessListModel::focus_on(size_t index) {
    focus_index_ = index;
    pinned_pid_.reset();

    if (index > 0) {
        pinned_pid_ = rows_[index]->pid;
    }
}


void ProcessListModel::reset_focus() {
    focus_index_ = 0;
    pinned_pid_.reset();
}
}