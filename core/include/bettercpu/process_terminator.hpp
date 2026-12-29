// core/include/bettercpu/process_terminator.hpp
#pragma once

#include "bettercpu/process_manager.hpp"

#include <string>
#include <vector>
#include <cstdint>
#include <functional>
#include <sys/types.h>





namespace bettercpu {
enum class TerminationResult {
    Terminated,
    Protected,
    Failed,
    Interrupted,
};


struct ProcessReference {
    pid_t pid;
    uint64_t start_ticks;
    std::string name;
};


class ProcessTerminator {
public:
    // The main process of the program comes first, an empty result means the target is protected
    std::vector<ProcessReference> find_program(const ProcessSample& target) const;
    TerminationResult terminate_process(const ProcessSample& target, const std::function<bool()>& should_abort) const;
    TerminationResult terminate_program(const std::vector<ProcessReference>& program, const std::function<bool()>& should_abort) const;

private:
    bool is_protected(const ProcessSample& target) const;
    ProcessReference find_program_root(const ProcessSample& target) const;
    void add_descendants(std::vector<ProcessReference>& members) const;
    TerminationResult terminate_members(std::vector<ProcessReference> members, bool includes_descendants, const std::function<bool()>& should_abort) const;
    bool is_alive(const ProcessReference& member) const;
    bool any_alive(const std::vector<ProcessReference>& members) const;
    void signal_members(const std::vector<ProcessReference>& members, int signal_number) const;
    bool wait_for_exit(const std::vector<ProcessReference>& members, int timeout_ms, const std::function<bool()>& should_abort) const;
};
}