// core/src/pressure_trigger.cpp
#include "bettercpu/pressure_trigger.hpp"

#include <poll.h>
#include <fcntl.h>
#include <unistd.h>





namespace bettercpu {
PressureTrigger::PressureTrigger(): file_descriptor_(-1) {
}


PressureTrigger::~PressureTrigger() {
    close();
}


bool PressureTrigger::open(const std::string& path, int stall_us, int window_us) {
    close();
    file_descriptor_ = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);

    if (file_descriptor_ < 0) {
        return false;
    }

    std::string trigger = "some " + std::to_string(stall_us) + " " + std::to_string(window_us);

    if (::write(file_descriptor_, trigger.c_str(), trigger.size() + 1) < 0) {
        close();

        return false;
    }


    return true;
}


// poll ignores a negative descriptor, so kernels without PSI triggers simply sleep for the whole timeout
void PressureTrigger::wait(int timeout_ms) {
    struct pollfd descriptor{};
    descriptor.fd = file_descriptor_;
    descriptor.events = POLLPRI;

    if (poll(&descriptor, 1, timeout_ms) > 0 && (descriptor.revents & POLLERR) != 0) {
        close();
    }
}


void PressureTrigger::close() {
    if (file_descriptor_ >= 0) {
        ::close(file_descriptor_);
        file_descriptor_ = -1;
    }
}
}