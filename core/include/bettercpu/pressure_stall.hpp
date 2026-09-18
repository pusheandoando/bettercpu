// core/include/bettercpu/pressure_stall.hpp
#pragma once

#include <string>





namespace bettercpu {
struct PressureAverages {
    double avg10;
    double avg60;
    double avg300;
    bool valid;
};


class PressureStallInfo {
public:
    PressureAverages read_cpu_some() const;
    PressureAverages read_memory_some() const;
    PressureAverages read_io_some() const;

private:
    PressureAverages read_resource(const std::string& path, const std::string& line_prefix) const;
    bool parse_named_average(const std::string& token, const std::string& name, double& value) const;
};
}