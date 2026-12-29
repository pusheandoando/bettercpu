// core/src/process_reader.cpp
#include "bettercpu/process_reader.hpp"

#include <pwd.h>
#include <ctime>
#include <cctype>
#include <fstream>
#include <sstream>
#include <dirent.h>
#include <iterator>
#include <sys/stat.h>
#include <filesystem>
#include <system_error>





namespace bettercpu {
namespace {
constexpr uint64_t kKernelThreadFlag = 0x00200000;
constexpr uint64_t kNanosecondsPerSecond = 1000000000;
constexpr size_t kParentPidField = 1;
constexpr size_t kFlagsField = 6;
constexpr size_t kStartTimeField = 19;
constexpr size_t kResidentPagesField = 21;


// Process controlled text reaches the terminal, so anything that could form an escape sequence or break the column layout is replaced
std::string sanitize(std::string text) {
    for (char& character : text) {
        unsigned char value = static_cast<unsigned char>(character);

        if (value == '\0' || value == '\n' || value == '\t') {
            character = ' ';
        } else if (value < 32 || value >= 127) {
            character = '?';
        }
    }


    return text;
}


std::string read_file_contents(const std::string& path) {
    std::ifstream file(path);
    std::istreambuf_iterator<char> content_begin(file);
    std::istreambuf_iterator<char> content_end;


    return std::string(content_begin, content_end);
}
}


std::vector<pid_t> list_process_ids() {
    std::vector<pid_t> process_ids;
    DIR* proc_dir = opendir("/proc");

    if (proc_dir == nullptr) {
        return process_ids;
    }

    struct dirent* entry;

    while ((entry = readdir(proc_dir)) != nullptr) {
        if (std::isdigit(static_cast<unsigned char>(entry->d_name[0]))) {
            long process_id = std::stol(entry->d_name);
            process_ids.push_back(static_cast<pid_t>(process_id));
        }
    }

    closedir(proc_dir);


    return process_ids;
}


std::optional<ProcessStat> read_process_stat(pid_t pid) {
    std::string path = "/proc/" + std::to_string(pid) + "/stat";
    std::string content = read_file_contents(path);

    size_t name_start = content.find('(');
    size_t name_end = content.rfind(')');

    if (name_start == std::string::npos || name_end == std::string::npos || name_end + 2 >= content.size()) {
        return std::nullopt;
    }

    std::string trailing_content = content.substr(name_end + 2);
    std::istringstream stream(trailing_content);
    std::vector<std::string> fields;
    std::string field;

    while (fields.size() <= kResidentPagesField && stream >> field) {
        fields.push_back(field);
    }

    if (fields.size() <= kResidentPagesField) {
        return std::nullopt;
    }

    ProcessStat stat{};
    std::string raw_name = content.substr(name_start + 1, name_end - name_start - 1);
    stat.name = sanitize(raw_name);
    stat.state = fields[0][0];
    long parent_pid = std::stol(fields[kParentPidField]);
    stat.parent_pid = static_cast<pid_t>(parent_pid);
    uint64_t flags = std::stoull(fields[kFlagsField]);
    stat.is_kernel_thread = (flags & kKernelThreadFlag) != 0;
    stat.start_ticks = std::stoull(fields[kStartTimeField]);
    stat.resident_pages = std::stoull(fields[kResidentPagesField]);


    return stat;
}


std::optional<uint64_t> read_process_cpu_time_ns(pid_t pid) {
    clockid_t clock_id{};

    if (clock_getcpuclockid(pid, &clock_id) != 0) {
        return std::nullopt;
    }

    struct timespec cpu_time{};

    if (clock_gettime(clock_id, &cpu_time) != 0) {
        return std::nullopt;
    }


    return static_cast<uint64_t>(cpu_time.tv_sec) * kNanosecondsPerSecond + static_cast<uint64_t>(cpu_time.tv_nsec);
}


std::string read_process_command(pid_t pid) {
    std::string path = "/proc/" + std::to_string(pid) + "/cmdline";
    std::string command = read_file_contents(path);

    while (!command.empty() && command.back() == '\0') {
        command.pop_back();
    }


    return sanitize(command);
}


std::string read_process_owner(pid_t pid) {
    struct stat information{};
    std::string path = "/proc/" + std::to_string(pid);

    if (stat(path.c_str(), &information) != 0) {
        return "?";
    }

    struct passwd* account = getpwuid(information.st_uid);

    if (account == nullptr) {
        return std::to_string(information.st_uid);
    }


    return sanitize(account->pw_name);
}

std::string read_process_executable(pid_t pid) {
    std::string link_path = "/proc/" + std::to_string(pid) + "/exe";
    std::error_code error_code;
    std::filesystem::path executable = std::filesystem::read_symlink(link_path, error_code);

    if (error_code) {
        return "";
    }


    return executable.string();
}
}