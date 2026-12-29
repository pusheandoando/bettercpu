// cli/src/process_screen.hpp
#pragma once

#include "process_details.hpp"
#include "process_list_model.hpp"
#include "system_header.hpp"
#include "terminal_session.hpp"

#include <string>
#include <vector>
#include <cstddef>
#include <optional>





namespace bettercpu::cli {
enum class InputMode {
    Browse,
    Search,
    Details,
};


struct StatusMessage {
    std::string text;
    bool is_error;
};


struct ScreenState {
    SystemSummary summary{};
    StatusMessage status{};
    InputMode mode = InputMode::Browse;
    std::optional<DetailsState> details;
    
    bool wraps_commands = true;
    size_t first_row = 0;
    size_t rows_on_page = 0;
};


std::vector<std::string> build_screen(const ProcessListModel& model, ScreenState& state, TerminalSize size);
}