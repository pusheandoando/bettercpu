// cli/src/process_details.hpp
#pragma once

#include "process_list_model.hpp"
#include "terminal_session.hpp"

#include "bettercpu/process_terminator.hpp"

#include <string>
#include <vector>
#include <cstddef>





namespace bettercpu::cli {
enum class ProcessAction {
    Cancel,
    KillProcess,
    KillProgram,
};


struct DetailsState {
    ProcessSample target;
    std::vector<ProcessReference> program;
    ProcessAction selected = ProcessAction::Cancel;
    
    size_t scroll_offset = 0;
};


ProcessAction previous_action(ProcessAction action);
ProcessAction next_action(ProcessAction action);
std::vector<std::string> build_details_screen(const ProcessListModel& model, DetailsState& details, TerminalSize size);
}