// cli/src/root_guard.cpp
#include "root_guard.hpp"
#include "bettercpu/colors.hpp"

#include <iostream>
#include <unistd.h>





namespace bettercpu::cli {
bool require_root() {
    if (geteuid() != 0) {
        std::cerr << CLR_LRED "[!!] root privileges required, run this command with sudo\n" CLR_RESET;

        return false;
    }


    return true;
}
}