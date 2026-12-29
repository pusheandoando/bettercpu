// core/src/cpu_stat_reader.cpp
#include "bettercpu/cpu_stat_reader.hpp"

#include <cctype>
#include <vector>
#include <fstream>
#include <sstream>
#include <algorithm>





namespace bettercpu {
namespace {
constexpr int kMinimumRequiredFields = 4;
}


bool CpuStatReader::parse_cpu_line(const std::string& line, std::string& label, CpuTimeFields& fields) const {
    if (line.rfind("cpu", 0) != 0) {
        return false;
    }

    std::istringstream stream(line);
    stream >> label;

    std::vector<uint64_t> values;
    uint64_t value = 0;

    while (stream >> value) {
        values.push_back(value);
    }

    if (static_cast<int>(values.size()) < kMinimumRequiredFields) {
        return false;
    }

    fields.user = values[0];
    fields.nice = values[1];
    fields.system = values[2];
    fields.idle = values[3];
    fields.iowait = 0;
    fields.irq = 0;
    fields.softirq = 0;
    fields.steal = 0;

    if (values.size() > 4) {
        fields.iowait = values[4];
    }

    if (values.size() > 5) {
        fields.irq = values[5];
    }

    if (values.size() > 6) {
        fields.softirq = values[6];
    }

    if (values.size() > 7) {
        fields.steal = values[7];
    }


    return true;
}


bool CpuStatReader::extract_cpu_index(const std::string& label, int& cpu_id) const {
    std::string index_token = label.substr(3);

    if (index_token.empty()) {
        return false;
    }

    for (char character : index_token) {
        if (!std::isdigit(static_cast<unsigned char>(character))) {
            return false;
        }
    }

    cpu_id = std::stoi(index_token);


    return true;
}





CpuStatSnapshot CpuStatReader::read_snapshot() const {
    CpuStatSnapshot snapshot{};
    snapshot.aggregate_valid = false;
    std::ifstream file("/proc/stat");

    if (!file.is_open()) {
        return snapshot;
    }

    std::string line;

    while (std::getline(file, line)) {
        if (line.rfind("cpu", 0) != 0) {
            break;
        }

        std::string label;
        CpuTimeFields fields{};

        if (!parse_cpu_line(line, label, fields)) {
            continue;
        }

        if (label == "cpu") {
            snapshot.aggregate = fields;
            snapshot.aggregate_valid = true;
            continue;
        }

        int cpu_id = 0;

        if (!extract_cpu_index(label, cpu_id)) {
            continue;
        }

        snapshot.per_cpu[cpu_id] = fields;
    }


    return snapshot;
}


uint64_t CpuStatReader::total_ticks(const CpuTimeFields& fields) const {
    return fields.user + fields.nice + fields.system + fields.idle + fields.iowait + fields.irq + fields.softirq + fields.steal;
}


double CpuStatReader::delta_usage_percent(const CpuTimeFields& previous, const CpuTimeFields& current) const {
    uint64_t previous_total = total_ticks(previous);
    uint64_t current_total = total_ticks(current);

    if (current_total <= previous_total) {
        return 0.0;
    }

    uint64_t total_delta = current_total - previous_total;
    uint64_t previous_idle = previous.idle + previous.iowait;
    uint64_t current_idle = current.idle + current.iowait;
    uint64_t idle_delta = 0;

    if (current_idle >= previous_idle) {
        idle_delta = current_idle - previous_idle;
    }

    double usage_ratio = 1.0 - (static_cast<double>(idle_delta) / static_cast<double>(total_delta));


    return std::clamp(usage_ratio * 100.0, 0.0, 100.0);
}


// The kernel reports time spent on reniced tasks in its own field, so excluding it yields a nice aware load figure without walking /proc at all
double CpuStatReader::delta_priority_usage_percent(const CpuTimeFields& previous, const CpuTimeFields& current) const {
    uint64_t previous_total = total_ticks(previous);
    uint64_t current_total = total_ticks(current);

    if (current_total <= previous_total) {
        return 0.0;
    }

    uint64_t total_delta = current_total - previous_total;
    uint64_t previous_busy = previous.user + previous.system + previous.irq + previous.softirq + previous.steal;
    uint64_t current_busy = current.user + current.system + current.irq + current.softirq + current.steal;
    uint64_t busy_delta = 0;

    if (current_busy >= previous_busy) {
        busy_delta = current_busy - previous_busy;
    }

    double usage_ratio = static_cast<double>(busy_delta) / static_cast<double>(total_delta);


    return std::clamp(usage_ratio * 100.0, 0.0, 100.0);
}
}