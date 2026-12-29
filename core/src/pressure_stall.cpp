// core/src/pressure_stall.cpp
#include "bettercpu/pressure_stall.hpp"

#include <fstream>
#include <sstream>
#include <exception>





namespace bettercpu {
bool PressureStallInfo::parse_named_average(const std::string& token, const std::string& name, double& value) const {
    std::string prefix = name + "=";

    if (token.rfind(prefix, 0) != 0) {
        return false;
    }

    try {
        std::string number = token.substr(prefix.size());
        value = std::stod(number);
    } catch (const std::exception&) {
        return false;
    }


    return true;
}





PressureAverages PressureStallInfo::read_resource(const std::string& path, const std::string& line_prefix) const {
    PressureAverages averages{};
    averages.valid = false;
    std::ifstream file(path);

    if (!file.is_open()) {
        return averages;
    }

    std::string line;

    while (std::getline(file, line)) {
        if (line.rfind(line_prefix, 0) != 0) {
            continue;
        }

        std::istringstream stream(line);
        std::string token;

        while (stream >> token) {
            parse_named_average(token, "avg10", averages.avg10);
            parse_named_average(token, "avg60", averages.avg60);
            parse_named_average(token, "avg300", averages.avg300);
        }

        averages.valid = true;
        break;
    }


    return averages;
}


PressureAverages PressureStallInfo::read_cpu_some() const {
    return read_resource("/proc/pressure/cpu", "some ");
}


PressureAverages PressureStallInfo::read_memory_some() const {
    return read_resource("/proc/pressure/memory", "some ");
}


PressureAverages PressureStallInfo::read_io_some() const {
    return read_resource("/proc/pressure/io", "some ");
}
}