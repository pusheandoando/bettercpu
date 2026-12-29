// core/src/elasticity.cpp
#include "bettercpu/elasticity.hpp"

#include <cstring>
#include <unistd.h>
#include <algorithm>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>





namespace bettercpu {
namespace {
constexpr double kInitialPeakIpc = 1.0;
// Very short samples produce IPC spikes that would distort the calibration
constexpr uint64_t kMinimumCalibrationCycles = 10000000;


long perf_event_open(struct perf_event_attr* attr, pid_t pid, int cpu_id, int group_fd, unsigned long flags) {
    return syscall(__NR_perf_event_open, attr, pid, cpu_id, group_fd, flags);
}


int open_hardware_counter(uint64_t config, int cpu_id, int group_fd) {
    struct perf_event_attr attr;
    std::memset(&attr, 0, sizeof(attr));
    attr.type = PERF_TYPE_HARDWARE;
    attr.size = sizeof(attr);
    attr.config = config;
    attr.disabled = 0;

    if (group_fd == -1) {
        attr.disabled = 1;
    }

    attr.exclude_kernel = 0;
    attr.exclude_hv = 1;
    attr.read_format = PERF_FORMAT_GROUP;
    long file_descriptor = perf_event_open(&attr, -1, cpu_id, group_fd, 0);


    return static_cast<int>(file_descriptor);
}
}


PerformanceElasticity::PerformanceElasticity()
    : cycles_fd_(-1), instructions_fd_(-1), stalled_cycles_backend_fd_(-1), peak_ipc_(kInitialPeakIpc) {
}


PerformanceElasticity::~PerformanceElasticity() {
    close();
}


bool PerformanceElasticity::open_for_cpu(int cpu_id) {
    close();

    cycles_fd_ = open_hardware_counter(PERF_COUNT_HW_CPU_CYCLES, cpu_id, -1);

    if (cycles_fd_ < 0) {
        return false;
    }

    instructions_fd_ = open_hardware_counter(PERF_COUNT_HW_INSTRUCTIONS, cpu_id, cycles_fd_);

    if (instructions_fd_ < 0) {
        close();
        
        return false;
    }

    // Many processors do not expose this event, so the probe keeps working with cycles and instructions alone
    stalled_cycles_backend_fd_ = open_hardware_counter(PERF_COUNT_HW_STALLED_CYCLES_BACKEND, cpu_id, cycles_fd_);

    ioctl(cycles_fd_, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);
    ioctl(cycles_fd_, PERF_EVENT_IOC_ENABLE, PERF_IOC_FLAG_GROUP);


    return true;
}


void PerformanceElasticity::close() {
    if (stalled_cycles_backend_fd_ != -1) {
        ::close(stalled_cycles_backend_fd_);
        stalled_cycles_backend_fd_ = -1;
    }

    if (instructions_fd_ != -1) {
        ::close(instructions_fd_);
        instructions_fd_ = -1;
    }

    if (cycles_fd_ != -1) {
        ::close(cycles_fd_);
        cycles_fd_ = -1;
    }
}


std::optional<PerformanceCounterSample> PerformanceElasticity::read_and_reset() const {
    if (cycles_fd_ == -1) {
        return std::nullopt;
    }

    struct GroupReadBuffer {
        uint64_t count;
        uint64_t values[3];
    } buffer;

    ssize_t bytes_read = ::read(cycles_fd_, &buffer, sizeof(buffer));

    uint64_t expected_count = 2;

    if (stalled_cycles_backend_fd_ != -1) {
        expected_count = 3;
    }

    ssize_t expected_bytes = static_cast<ssize_t>((expected_count + 1) * sizeof(uint64_t));

    if (bytes_read != expected_bytes || buffer.count != expected_count) {
        return std::nullopt;
    }

    PerformanceCounterSample sample{};
    sample.cycles = buffer.values[0];
    sample.instructions = buffer.values[1];

    if (expected_count == 3) {
        sample.stalled_cycles_backend = buffer.values[2];
    }

    ioctl(cycles_fd_, PERF_EVENT_IOC_RESET, PERF_IOC_FLAG_GROUP);


    return sample;
}


double PerformanceElasticity::compute_score(const PerformanceCounterSample& sample) {
    if (sample.cycles == 0) {
        return 0.0;
    }

    double ipc = static_cast<double>(sample.instructions) / static_cast<double>(sample.cycles);
    double backend_stall_ratio = static_cast<double>(sample.stalled_cycles_backend) / static_cast<double>(sample.cycles);
    backend_stall_ratio = std::clamp(backend_stall_ratio, 0.0, 1.0);

    if (sample.cycles >= kMinimumCalibrationCycles) {
        peak_ipc_ = std::max(peak_ipc_, ipc);
    }

    double ipc_component = std::clamp(ipc / peak_ipc_, 0.0, 1.0);


    return ipc_component * (1.0 - backend_stall_ratio);
}
}