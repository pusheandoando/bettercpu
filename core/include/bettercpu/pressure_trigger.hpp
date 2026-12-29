// core/include/bettercpu/pressure_trigger.hpp
#pragma once

#include <string>





namespace bettercpu {
class PressureTrigger {
public:
    PressureTrigger();
    ~PressureTrigger();
    PressureTrigger(const PressureTrigger&) = delete;
    PressureTrigger& operator=(const PressureTrigger&) = delete;
    bool open(const std::string& path, int stall_us, int window_us);
    void wait(int timeout_ms);

private:
    void close();
    int file_descriptor_;
};
}