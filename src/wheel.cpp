#include "wheel.hpp"
#include "utilities.hpp"
#include <algorithm>

WheelController::WheelController(const HidDevice& device)
    : device_(device), hidpp_(std::make_unique<G920Hidpp>(device)) {}

WheelController::~WheelController() {
    if (hidpp_) hidpp_->stop_all();
}

bool WheelController::initialize() {
    if (initialized_) return true;
    if (!device_.is_hidpp_long_collection()) return false;
    initialized_ = hidpp_->initialize();
    if (initialized_) Logger::info("Logitech G920 HID++ force feedback is ready");
    return initialized_;
}

bool WheelController::calibrate() {
    return initialized_;
}

std::int16_t WheelController::nibble_coefficient(std::uint8_t value) {
    return static_cast<std::int16_t>((std::min<unsigned>(15, value) * 32767U) / 15U);
}

std::uint16_t WheelController::byte_saturation(std::uint8_t value) {
    return static_cast<std::uint16_t>((static_cast<unsigned>(value) * 32767U) / 255U);
}

bool WheelController::enable_autocenter() {
    autocenter_enabled_ = true;
    return hidpp_->set_autocenter(autocenter_magnitude_);
}

bool WheelController::disable_autocenter() {
    autocenter_enabled_ = false;
    return hidpp_->set_autocenter(0);
}

bool WheelController::set_autocenter_spring(std::uint8_t k1, std::uint8_t k2, std::uint8_t clip) {
    (void)k1;
    (void)k2;
    autocenter_magnitude_ = byte_saturation(clip);
    return !autocenter_enabled_ || hidpp_->set_autocenter(autocenter_magnitude_);
}

bool WheelController::set_custom_spring(std::uint8_t d1, std::uint8_t d2, std::uint8_t k1,
                                        std::uint8_t k2, std::uint8_t s1, std::uint8_t s2,
                                        std::uint8_t clip) {
    const auto deadband = static_cast<std::uint16_t>(
        (static_cast<unsigned>(std::max(d1, d2)) * 32767U) / 15U);
    const auto clip_saturation = byte_saturation(clip);
    const auto left_saturation = std::min<std::uint16_t>(
        clip_saturation, static_cast<std::uint16_t>((std::min<unsigned>(15, s1) * 32767U) / 15U));
    const auto right_saturation = std::min<std::uint16_t>(
        clip_saturation, static_cast<std::uint16_t>((std::min<unsigned>(15, s2) * 32767U) / 15U));
    return hidpp_->set_spring(nibble_coefficient(k1), nibble_coefficient(k2),
                              left_saturation, right_saturation, deadband);
}

bool WheelController::set_constant_force(std::uint8_t force_level) {
    const int centered = static_cast<int>(force_level) - 128;
    const auto directinput_force = static_cast<std::int16_t>(
        std::clamp((centered * 10000) / 127, -10000, 10000));
    return hidpp_->set_constant_force(directinput_force);
}

bool WheelController::set_damper(std::uint8_t k1, std::uint8_t k2,
                                 std::uint8_t s1, std::uint8_t s2) {
    const auto left_coefficient = static_cast<std::int16_t>(byte_saturation(k1));
    const auto right_coefficient = static_cast<std::int16_t>(byte_saturation(k2));
    return hidpp_->set_damper(left_coefficient, right_coefficient,
                              byte_saturation(s1), byte_saturation(s2));
}

bool WheelController::set_trapezoid(std::uint8_t l1, std::uint8_t l2,
                                    std::uint8_t t1, std::uint8_t t2,
                                    std::uint8_t t3, std::uint8_t s) {
    (void)l2;
    (void)t1;
    (void)t2;
    (void)t3;
    (void)s;
    return set_constant_force(l1);
}

bool WheelController::stop_forces() {
    return !initialized_ || hidpp_->stop_all();
}

bool WheelController::refresh_active_forces() {
    return initialized_ && hidpp_->refresh_active_effects();
}

bool WheelController::set_led_pattern(std::uint8_t pattern) {
    (void)pattern;
    return true;
}

bool WheelController::set_gain_percent(std::uint8_t percent) {
    return initialized_ && hidpp_->set_gain_percent(percent);
}

bool WheelController::set_aperture(std::uint16_t degrees) {
    return initialized_ && hidpp_->set_aperture(degrees);
}

bool WheelController::safe_test() {
    return initialized_ && hidpp_->safe_test();
}
