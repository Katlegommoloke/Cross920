#pragma once

#include "g920_hidpp.hpp"
#include "types.hpp"
#include <cstdint>
#include <memory>

class WheelController {
public:
    explicit WheelController(const HidDevice& device);
    ~WheelController();

    WheelController(const WheelController&) = delete;
    WheelController& operator=(const WheelController&) = delete;

    bool initialize();
    bool calibrate();
    bool enable_autocenter();
    bool disable_autocenter();
    bool set_autocenter_spring(std::uint8_t k1, std::uint8_t k2, std::uint8_t clip);
    bool set_custom_spring(std::uint8_t d1, std::uint8_t d2, std::uint8_t k1, std::uint8_t k2,
                           std::uint8_t s1, std::uint8_t s2, std::uint8_t clip);
    bool set_constant_force(std::uint8_t force_level);
    bool set_damper(std::uint8_t k1, std::uint8_t k2, std::uint8_t s1, std::uint8_t s2);
    bool set_trapezoid(std::uint8_t l1, std::uint8_t l2, std::uint8_t t1, std::uint8_t t2,
                       std::uint8_t t3, std::uint8_t s);
    bool stop_forces();
    bool refresh_active_forces();
    bool set_led_pattern(std::uint8_t pattern);
    bool set_gain_percent(std::uint8_t percent);
    bool set_aperture(std::uint16_t degrees);
    bool safe_test();

    bool is_initialized() const noexcept { return initialized_; }
    bool is_calibrated() const noexcept { return initialized_; }
    const HidDevice& device() const noexcept { return device_; }
    G920Hidpp::Diagnostics diagnostics() const { return hidpp_->diagnostics(); }
    const std::string& last_error() const { return hidpp_->last_error(); }

private:
    static std::int16_t nibble_coefficient(std::uint8_t value);
    static std::uint16_t byte_saturation(std::uint8_t value);

    HidDevice device_;
    std::unique_ptr<G920Hidpp> hidpp_;
    bool initialized_ = false;
    bool autocenter_enabled_ = false;
    std::uint16_t autocenter_magnitude_ = 0;
};
