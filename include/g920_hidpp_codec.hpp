#pragma once

#include "constants.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace cross920::hidpp {

enum class EffectType : std::uint8_t {
    constant = 0x00,
    sine = 0x01,
    square = 0x02,
    triangle = 0x03,
    sawtooth_up = 0x04,
    sawtooth_down = 0x05,
    spring = 0x06,
    damper = 0x07,
    friction = 0x08,
    inertia = 0x09,
    ramp = 0x0A,
};

enum class EffectState : std::uint8_t {
    query = 0x00,
    stop = 0x01,
    play = 0x02,
    pause = 0x03,
};

struct Request {
    std::array<std::uint8_t, HIDPP_VERY_LONG_SIZE> bytes{};
    std::size_t size = 0;
};

struct Envelope {
    std::uint16_t attack_level = 0;
    std::uint16_t attack_ms = 0;
    std::uint16_t fade_level = 0;
    std::uint16_t fade_ms = 0;
};

Request make_request(std::uint8_t feature_index, std::uint8_t function,
                     std::span<const std::uint8_t> parameters, std::uint8_t software_id = 1);
bool matches_reply(std::span<const std::uint8_t> report, std::uint8_t feature_index,
                   std::uint8_t function, std::uint8_t software_id = 1);
bool is_error_reply(std::span<const std::uint8_t> report, std::uint8_t feature_index,
                    std::uint8_t function, std::uint8_t software_id = 1);

std::vector<std::uint8_t> constant_effect(std::uint8_t slot, std::int16_t force,
                                          std::uint16_t duration_ms = FORCE_WATCHDOG_DURATION_MS,
                                          std::uint16_t delay_ms = 0,
                                          Envelope envelope = {});
std::vector<std::uint8_t> condition_effect(std::uint8_t slot, EffectType type,
                                           std::int16_t left_coefficient,
                                           std::int16_t right_coefficient,
                                           std::uint16_t left_saturation,
                                           std::uint16_t right_saturation,
                                           std::uint16_t deadband = 0,
                                           std::int16_t center = 0,
                                           bool autostart = false,
                                           std::uint16_t duration_ms = FORCE_WATCHDOG_DURATION_MS);
std::vector<std::uint8_t> periodic_effect(std::uint8_t slot, EffectType type,
                                          std::uint16_t magnitude, std::int16_t offset,
                                          std::uint16_t period_ms, std::uint16_t phase,
                                          std::uint16_t duration_ms,
                                          Envelope envelope = {}, bool autostart = false);

std::int16_t directinput_force_to_hidpp(std::int32_t value);
std::uint16_t percent_to_gain(std::uint8_t percent);

}  // namespace cross920::hidpp
