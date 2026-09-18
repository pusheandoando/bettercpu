// core/include/bettercpu/turbo_control.hpp
#pragma once

#include <optional>





namespace bettercpu {
class TurboControl {
public:
    bool is_supported() const;
    std::optional<bool> is_enabled() const;
    bool set_enabled(bool enabled) const;
};
}