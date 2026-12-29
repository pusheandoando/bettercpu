// cli/src/process_view.cpp
#include "process_view.hpp"

#include "key_reader.hpp"
#include "process_list_model.hpp"
#include "process_screen.hpp"
#include "root_guard.hpp"
#include "terminal_session.hpp"
#include "value_format.hpp"

#include "bettercpu/colors.hpp"
#include "bettercpu/cpu_stat_reader.hpp"
#include "bettercpu/memguard.hpp"
#include "bettercpu/process_manager.hpp"
#include "bettercpu/process_terminator.hpp"

#include <chrono>
#include <string>
#include <cstdlib>
#include <iostream>
#include <unistd.h>
#include <termios.h>
#include <algorithm>
#include <exception>
#include <functional>





namespace bettercpu::cli {
namespace {
using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds kRefreshInterval(1500);
constexpr std::chrono::milliseconds kOrderHold(3000);
constexpr std::chrono::milliseconds kStatusDuration(5000);


constexpr int kInitialSampleMs = 200;
constexpr size_t kDetailsScrollStep = 5;





class ProcessTui {
public:
    explicit ProcessTui(TerminalSession& session): session_(session) {}


    void run() {
        process_manager_.collect_processes();
        previous_cpu_ = cpu_stat_reader_.read_snapshot();
        process_input(kInitialSampleMs);
        refresh();

        while (is_running()) {
            if (Clock::now() >= next_refresh_) {
                refresh();
            }

            render();
            int timeout_ms = milliseconds_until_refresh();
            process_input(timeout_ms);
        }
    }


private:
    bool is_running() const {
        return !quit_ && !session_.quit_requested() && !key_reader_.input_closed();
    }


    void process_input(int timeout_ms) {
        std::vector<KeyPress> keys = key_reader_.read_keys(timeout_ms);
        handle_keys(keys);
    }


    int milliseconds_until_refresh() const {
        auto time_left = next_refresh_ - Clock::now();
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(time_left);
        long long remaining_ms = std::max<long long>(remaining.count(), 0);


        return static_cast<int>(remaining_ms);
    }


    void refresh() {
        bool keep_order = Clock::now() - last_navigation_ < kOrderHold;

        std::vector<ProcessSample> processes = process_manager_.collect_processes();
        model_.update(std::move(processes), keep_order);
        refresh_summary();
        refresh_details();

        next_refresh_ = Clock::now() + kRefreshInterval;
    }


    void refresh_summary() {
        CpuStatSnapshot current_cpu = cpu_stat_reader_.read_snapshot();
        state_.summary.cpu_percent = cpu_stat_reader_.delta_usage_percent(previous_cpu_.aggregate, current_cpu.aggregate);
        previous_cpu_ = current_cpu;

        MemoryUsage memory = mem_guard_.read_memory_usage();
        state_.summary.total_memory_kb = memory.total_kb;
        state_.summary.used_memory_kb = memory.total_kb - memory.available_kb;

        int sample_count = static_cast<int>(state_.summary.load_average.size());
        getloadavg(state_.summary.load_average.data(), sample_count);
    }


    void refresh_details() {
        if (!state_.details.has_value()) {
            return;
        }

        DetailsState& details = state_.details.value();
        const ProcessSample* current = model_.find(details.target.pid);

        if (current == nullptr || current->start_ticks != details.target.start_ticks) {
            std::string label = process_label(details.target);
            close_details();
            show_status(label + " has already exited", false);

            return;
        }

        details.target = *current;
        details.program = process_terminator_.find_program(*current);
    }


    void render() {
        TerminalSize size = session_.size();

        if (Clock::now() >= status_deadline_) {
            state_.status = StatusMessage{};
        }

        std::vector<std::string> lines = build_screen(model_, state_, size);
        session_.draw(lines);
    }


    void handle_keys(const std::vector<KeyPress>& keys) {
        for (const auto& key : keys) {
            switch (state_.mode) {
                case InputMode::Browse:
                    handle_browse_key(key);
                    break;
                case InputMode::Search:
                    handle_search_key(key);
                    break;
                case InputMode::Details:
                    handle_details_key(key);
                    break;
            }
        }
    }


    bool handle_movement_key(const KeyPress& key) {
        long long page_step = std::max<long long>(static_cast<long long>(state_.rows_on_page) - 1, 1);

        switch (key.type) {
            case KeyType::Up:
                model_.move_focus(-1);
                break;
            case KeyType::Down:
                model_.move_focus(1);
                break;
            case KeyType::PageUp:
                model_.move_focus(-page_step);
                break;
            case KeyType::PageDown:
                model_.move_focus(page_step);
                break;
            case KeyType::Home:
                model_.move_to_first();
                break;
            case KeyType::End:
                model_.move_to_last();
                break;
            default:
                return false;
        }

        last_navigation_ = Clock::now();


        return true;
    }


    void handle_browse_key(const KeyPress& key) {
        if (handle_movement_key(key)) {
            return;
        }

        switch (key.type) {
            case KeyType::Enter:
                open_details();
                break;
            case KeyType::Tab:
                model_.cycle_sort_column();
                break;
            case KeyType::Escape:
                if (model_.filter().empty()) {
                    quit_ = true;
                } else {
                    model_.set_filter("");
                }
                break;
            case KeyType::Character:
                handle_command(key.character);
                break;
            default:
                break;
        }
    }


    void handle_command(char command) {
        if (command == 'q') {
            quit_ = true;
        } else if (command == '/' || command == ':') {
            state_.mode = InputMode::Search;
        } else if (command == 'r') {
            model_.reverse_sort_order();
        } else if (command == 'w') {
            state_.wraps_commands = !state_.wraps_commands;
        }
    }


    void handle_search_key(const KeyPress& key) {
        if (handle_movement_key(key)) {
            return;
        }

        switch (key.type) {
            case KeyType::Character:
                append_search_character(key.character);
                break;
            case KeyType::Backspace:
                erase_search_character();
                break;
            case KeyType::Enter:
                state_.mode = InputMode::Browse;
                break;
            case KeyType::Escape:
                close_search();
                break;
            default:
                break;
        }
    }


    void handle_details_key(const KeyPress& key) {
        DetailsState& details = state_.details.value();

        switch (key.type) {
            case KeyType::Up:
                details.selected = previous_action(details.selected);
                break;
            case KeyType::Down:
                details.selected = next_action(details.selected);
                break;
            case KeyType::PageUp:
                details.scroll_offset -= std::min(details.scroll_offset, kDetailsScrollStep);
                break;
            case KeyType::PageDown:
                details.scroll_offset += kDetailsScrollStep;
                break;
            case KeyType::Enter:
                confirm_action();
                break;
            case KeyType::Escape:
                close_details();
                break;
            case KeyType::Character:
                if (key.character == 'q') {
                    close_details();
                }
                break;
            default:
                break;
        }
    }


    void open_details() {
        const ProcessSample* process = model_.focused();

        if (process == nullptr) {
            return;
        }

        DetailsState details{};
        details.target = *process;
        details.program = process_terminator_.find_program(*process);
        state_.details = std::move(details);
        state_.mode = InputMode::Details;
    }


    void close_details() {
        state_.mode = InputMode::Browse;
        state_.details.reset();
    }


    void confirm_action() {
        const DetailsState details = state_.details.value();
        close_details();

        switch (details.selected) {
            case ProcessAction::KillProcess:
                kill_process(details.target);
                break;
            case ProcessAction::KillProgram:
                kill_program(details.program);
                break;
            case ProcessAction::Cancel:
                break;
        }
    }


    void append_search_character(char character) {
        std::string filter = model_.filter();
        filter += character;
        model_.set_filter(filter);
    }


    void erase_search_character() {
        std::string filter = model_.filter();

        if (filter.empty()) {
            close_search();
            return;
        }

        filter.pop_back();
        model_.set_filter(filter);
    }


    void close_search() {
        state_.mode = InputMode::Browse;
        model_.set_filter("");
    }


    void show_status(const std::string& text, bool is_error) {
        state_.status = StatusMessage{text, is_error};
        status_deadline_ = Clock::now() + kStatusDuration;
    }


    std::string process_label(const ProcessSample& process) const {
        return process.name + " (PID " + std::to_string(process.pid) + ")";
    }


    std::function<bool()> abort_check() const {
        return [this]() {
            return session_.quit_requested();
        };
    }


    void kill_process(const ProcessSample& target) {
        const std::string label = process_label(target);
        announce_termination(label);
        TerminationResult result = process_terminator_.terminate_process(target, abort_check());
        report_termination(label, result);
    }


    void kill_program(const std::vector<ProcessReference>& program) {
        if (program.empty()) {
            show_status("This process is protected and cannot be killed", true);

            return;
        }

        const std::string label = program.front().name + " (" + format_process_count(program.size()) + ")";
        announce_termination(label);
        TerminationResult result = process_terminator_.terminate_program(program, abort_check());
        report_termination(label, result);
    }


    void announce_termination(const std::string& label) {
        show_status("Closing " + label + "...", false);
        render();
    }


    void report_termination(const std::string& label, TerminationResult result) {
        switch (result) {
            case TerminationResult::Terminated:
                show_status("Closed " + label, false);
                break;
            case TerminationResult::Protected:
                show_status(label + " is protected and cannot be killed", true);
                break;
            case TerminationResult::Interrupted:
                show_status("Interrupted while closing " + label, true);
                break;
            case TerminationResult::Failed:
            default:
                show_status("Could not close " + label, true);
                break;
        }

        // Keys typed while waiting must not act on whatever row is focused afterwards
        tcflush(STDIN_FILENO, TCIFLUSH);
        last_navigation_ = Clock::time_point{};
        refresh();
    }


    TerminalSession& session_;
    KeyReader key_reader_;
    ProcessListModel model_;
    ProcessManager process_manager_;
    ProcessTerminator process_terminator_;
    CpuStatReader cpu_stat_reader_;
    MemGuard mem_guard_;
    CpuStatSnapshot previous_cpu_{};
    ScreenState state_{};

    bool quit_ = false;

    Clock::time_point next_refresh_{};
    Clock::time_point last_navigation_{};
    Clock::time_point status_deadline_{};
};
}





int run_process_command() {
    if (!require_root()) {
        return 1;
    }

    // Catching here guarantees the stack unwinds, which is what restores the terminal
    try {
        TerminalSession session;

        if (!session.is_active()) {
            std::cerr << CLR_LRED "[!!] 'p' needs an interactive terminal\n" CLR_RESET;
            return 1;
        }

        ProcessTui tui(session);
        tui.run();
    } catch (const std::exception& error) {
        std::cerr << CLR_LRED "[!!] process view failed: " << error.what() << "\n" CLR_RESET;
        return 1;
    }


    return 0;
}
}