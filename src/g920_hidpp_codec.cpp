#include "g920_hidpp_codec.hpp"
#include <algorithm>
#include <stdexcept>

namespace cross920::hidpp {
namespace {

void put_u16(std::vector<std::uint8_t>& out, std::size_t offset, std::uint16_t value) {
    out[offset] = static_cast<std::uint8_t>(value >> 8);
    out[offset + 1] = static_cast<std::uint8_t>(value & 0xFF);
}

void put_i16(std::vector<std::uint8_t>& out, std::size_t offset, std::int16_t value) {
    put_u16(out, offset, static_cast<std::uint16_t>(value));
}

std::uint8_t function_byte(std::uint8_t function, std::uint8_t software_id) {
    return static_cast<std::uint8_t>((function << 4) | (software_id & 0x0F));
}

}  // namespace

Request make_request(std::uint8_t feature_index, std::uint8_t function,
                     std::span<const std::uint8_t> parameters, std::uint8_t software_id) {
    if (function > 0x0F || parameters.size() > HIDPP_VERY_LONG_SIZE - 4) {
        throw std::invalid_argument("invalid HID++ request");
    }

    Request request{};
    request.size = parameters.size() <= HIDPP_LONG_SIZE - 4 ? HIDPP_LONG_SIZE : HIDPP_VERY_LONG_SIZE;
    request.bytes[0] = request.size == HIDPP_LONG_SIZE ? HIDPP_REPORT_LONG : HIDPP_REPORT_VERY_LONG;
    request.bytes[1] = 0xFF;
    request.bytes[2] = feature_index;
    request.bytes[3] = function_byte(function, software_id);
    std::copy(parameters.begin(), parameters.end(), request.bytes.begin() + 4);
    return request;
}

bool matches_reply(std::span<const std::uint8_t> report, std::uint8_t feature_index,
                   std::uint8_t function, std::uint8_t software_id) {
    return report.size() >= 4 &&
           (report[0] == HIDPP_REPORT_LONG || report[0] == HIDPP_REPORT_VERY_LONG) &&
           report[1] == 0xFF && report[2] == feature_index &&
           report[3] == function_byte(function, software_id);
}

bool is_error_reply(std::span<const std::uint8_t> report, std::uint8_t feature_index,
                    std::uint8_t function, std::uint8_t software_id) {
    return report.size() >= 6 && report[1] == 0xFF && report[2] == 0x8F &&
           report[3] == feature_index && report[4] == function_byte(function, software_id);
}

std::vector<std::uint8_t> constant_effect(std::uint8_t slot, std::int16_t force,
                                          std::uint16_t duration_ms, std::uint16_t delay_ms,
                                          Envelope envelope) {
    std::vector<std::uint8_t> out(14, 0);
    out[0] = slot;
    out[1] = static_cast<std::uint8_t>(EffectType::constant);
    put_u16(out, 2, duration_ms);
    put_u16(out, 4, delay_ms);
    put_i16(out, 6, force);
    out[8] = static_cast<std::uint8_t>(std::min<std::uint16_t>(255, envelope.attack_level >> 7));
    put_u16(out, 9, envelope.attack_ms);
    out[11] = static_cast<std::uint8_t>(std::min<std::uint16_t>(255, envelope.fade_level >> 7));
    put_u16(out, 12, envelope.fade_ms);
    return out;
}

std::vector<std::uint8_t> condition_effect(std::uint8_t slot, EffectType type,
                                           std::int16_t left_coefficient,
                                           std::int16_t right_coefficient,
                                           std::uint16_t left_saturation,
                                           std::uint16_t right_saturation,
                                           std::uint16_t deadband,
                                           std::int16_t center,
                                           bool autostart,
                                           std::uint16_t duration_ms) {
    if (type != EffectType::spring && type != EffectType::damper &&
        type != EffectType::friction && type != EffectType::inertia) {
        throw std::invalid_argument("not a condition effect");
    }

    std::vector<std::uint8_t> out(18, 0);
    out[0] = slot;
    out[1] = static_cast<std::uint8_t>(type) | (autostart ? 0x80 : 0x00);
    put_u16(out, 2, duration_ms);
    put_u16(out, 6, static_cast<std::uint16_t>(std::min<std::uint32_t>(0x7FFF, left_saturation)));
    put_i16(out, 8, left_coefficient);
    put_u16(out, 10, static_cast<std::uint16_t>(std::min<std::uint32_t>(0x7FFF, deadband)));
    put_i16(out, 12, center);
    put_i16(out, 14, right_coefficient);
    put_u16(out, 16, static_cast<std::uint16_t>(std::min<std::uint32_t>(0x7FFF, right_saturation)));
    return out;
}

std::vector<std::uint8_t> periodic_effect(std::uint8_t slot, EffectType type,
                                          std::uint16_t magnitude, std::int16_t offset,
                                          std::uint16_t period_ms, std::uint16_t phase,
                                          std::uint16_t duration_ms, Envelope envelope, bool autostart) {
    const auto raw_type = static_cast<std::uint8_t>(type);
    if (raw_type < static_cast<std::uint8_t>(EffectType::sine) ||
        raw_type > static_cast<std::uint8_t>(EffectType::sawtooth_down)) {
        throw std::invalid_argument("not a periodic effect");
    }

    std::vector<std::uint8_t> out(20, 0);
    out[0] = slot;
    out[1] = raw_type | (autostart ? 0x80 : 0x00);
    put_u16(out, 2, duration_ms);
    put_u16(out, 6, std::min<std::uint16_t>(0x7FFF, magnitude));
    put_i16(out, 8, offset);
    put_u16(out, 10, std::max<std::uint16_t>(1, period_ms));
    put_u16(out, 12, phase);
    out[14] = static_cast<std::uint8_t>(std::min<std::uint16_t>(255, envelope.attack_level >> 7));
    put_u16(out, 15, envelope.attack_ms);
    out[17] = static_cast<std::uint8_t>(std::min<std::uint16_t>(255, envelope.fade_level >> 7));
    put_u16(out, 18, envelope.fade_ms);
    return out;
}

std::int16_t directinput_force_to_hidpp(std::int32_t value) {
    const auto clamped = std::clamp<std::int32_t>(value, -10000, 10000);
    return static_cast<std::int16_t>((clamped * 32767) / 10000);
}

std::uint16_t percent_to_gain(std::uint8_t percent) {
    const auto clamped = std::min<std::uint16_t>(100, percent);
    return static_cast<std::uint16_t>((clamped * 65535U) / 100U);
}

}  // namespace cross920::hidpp
