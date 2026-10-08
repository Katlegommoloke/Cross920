#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cross920::input {
enum class Pedal { none, accelerator, brake, clutch };

// The observed G920 collection is X/Y/Z/Rz (steering/three pedals).
// Preserve the alternate Z/Rz/Slider descriptor layout when Y is absent.
constexpr Pedal pedal_for_usage(std::uint32_t usage, bool has_y) {
    if (has_y) {
        if (usage == 0x31) return Pedal::accelerator;
        if (usage == 0x32) return Pedal::brake;
        if (usage == 0x35) return Pedal::clutch;
    } else {
        if (usage == 0x32) return Pedal::accelerator;
        if (usage == 0x35) return Pedal::brake;
        if (usage == 0x36) return Pedal::clutch;
    }
    return Pedal::none;
}

inline std::uint16_t normalize_axis(std::int64_t value, std::int64_t minimum,
                                    std::int64_t maximum, bool invert) {
    if (maximum <= minimum) return 0;
    const double unit = std::clamp((static_cast<double>(value) - static_cast<double>(minimum)) /
        (static_cast<double>(maximum) - static_cast<double>(minimum)), 0.0, 1.0);
    return static_cast<std::uint16_t>(std::lround((invert ? 1.0 - unit : unit) * 65535.0));
}
}
