// core/src/process_terminator.cpp
#include "bettercpu/process_terminator.hpp"
#include "bettercpu/process_reader.hpp"

#include <csignal>
#include <unistd.h>
#include <utility>
#include <unordered_map>
#include <unordered_set>





namespace bettercpu {
namespace {
constexpr int kGracePeriodMs = 3000;
constexpr int kForcedExitPeriodMs = 1000;
constexpr int kPollSliceMs = 50;
constexpr int kMaximumProgramDepth = 64;
constexpr const char* kServiceManagerName = "systemd";
}


std::vector<ProcessReference> ProcessTerminator::find_program(const ProcessSample& target) const {
    if (is_protected(target)) {
        return {};
    }

    std::vector<ProcessReference> members{find_program_root(target)};
    add_descendants(members);


    return members;
}


TerminationResult ProcessTerminator::terminate_process(const ProcessSample& target, const std::function<bool()>& should_abort) const {
    if (is_protected(target)) {
        return TerminationResult::Protected;
    }

    std::vector<ProcessReference> members{ProcessReference{target.pid, target.start_ticks, target.name}};


    return terminate_members(std::move(members), false, should_abort);
}


TerminationResult ProcessTerminator::terminate_program(const std::vector<ProcessReference>& program,
    const std::function<bool()>& should_abort) const {
    if (program.empty()) {
        return TerminationResult::Protected;
    }


    return terminate_members(program, true, should_abort);
}


bool ProcessTerminator::is_protected(const ProcessSample& target) const {
    return target.pid <= 1 || target.pid == getpid() || target.is_kernel_thread;
}


// Climbing only through parents that run the same executable keeps shells, desktops and service managers out of the program
ProcessReference ProcessTerminator::find_program_root(const ProcessSample& target) const {
    ProcessReference root{target.pid, target.start_ticks, target.name};
    const std::string executable = read_process_executable(target.pid);

    if (executable.empty()) {
        return root;
    }

    pid_t parent_pid = target.parent_pid;

    for (int depth = 0; depth < kMaximumProgramDepth && parent_pid > 1 && parent_pid != getpid(); depth++) {
        std::optional<ProcessStat> parent = read_process_stat(parent_pid);

        if (!parent.has_value() || parent->name == kServiceManagerName) {
            break;
        }

        if (read_process_executable(parent_pid) != executable) {
            break;
        }

        root = ProcessReference{parent_pid, parent->start_ticks, parent->name};
        parent_pid = parent->parent_pid;
    }


    return root;
}


void ProcessTerminator::add_descendants(std::vector<ProcessReference>& members) const {
    std::unordered_multimap<pid_t, ProcessReference> children;

    for (pid_t pid : list_process_ids()) {
        std::optional<ProcessStat> stat = read_process_stat(pid);

        if (stat.has_value() && pid != getpid()) {
            children.emplace(stat->parent_pid, ProcessReference{pid, stat->start_ticks, stat->name});
        }
    }

    std::unordered_set<pid_t> known_pids;

    for (const auto& member : members) {
        known_pids.insert(member.pid);
    }

    for (size_t index = 0; index < members.size(); index++) {
        // A dead member's pid may already belong to an unrelated process with its own children
        if (!is_alive(members[index])) {
            continue;
        }

        auto range = children.equal_range(members[index].pid);

        for (auto child = range.first; child != range.second; ++child) {
            if (known_pids.insert(child->second.pid).second) {
                members.push_back(child->second);
            }
        }
    }
}


TerminationResult ProcessTerminator::terminate_members(std::vector<ProcessReference> members, bool includes_descendants,
    const std::function<bool()>& should_abort) const {
    if (includes_descendants) {
        add_descendants(members);
    }

    signal_members(members, SIGTERM);

    // A stopped process cannot act on SIGTERM until it is resumed
    signal_members(members, SIGCONT);

    if (wait_for_exit(members, kGracePeriodMs, should_abort)) {
        return TerminationResult::Terminated;
    }

    if (should_abort()) {
        return TerminationResult::Interrupted;
    }

    // Children spawned during the grace period have to be killed too
    if (includes_descendants) {
        add_descendants(members);
    }

    signal_members(members, SIGKILL);

    if (wait_for_exit(members, kForcedExitPeriodMs, should_abort)) {
        return TerminationResult::Terminated;
    }


    return TerminationResult::Failed;
}


// The start time guards against signalling an unrelated process that reused the pid
bool ProcessTerminator::is_alive(const ProcessReference& member) const {
    std::optional<ProcessStat> stat = read_process_stat(member.pid);


    return stat.has_value() && stat->start_ticks == member.start_ticks && stat->state != 'Z';
}


bool ProcessTerminator::any_alive(const std::vector<ProcessReference>& members) const {
    for (const auto& member : members) {
        if (is_alive(member)) {
            return true;
        }
    }


    return false;
}


void ProcessTerminator::signal_members(const std::vector<ProcessReference>& members, int signal_number) const {
    for (const auto& member : members) {
        if (is_alive(member)) {
            kill(member.pid, signal_number);
        }
    }
}


bool ProcessTerminator::wait_for_exit(const std::vector<ProcessReference>& members, int timeout_ms,
    const std::function<bool()>& should_abort) const {
    for (int elapsed_ms = 0; elapsed_ms < timeout_ms && !should_abort(); elapsed_ms += kPollSliceMs) {
        if (!any_alive(members)) {
            return true;
        }

        usleep(static_cast<useconds_t>(kPollSliceMs) * 1000);
    }


    return !any_alive(members);
}
}