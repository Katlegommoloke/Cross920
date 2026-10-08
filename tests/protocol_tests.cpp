#include "ffb_bridge_protocol.hpp"
#include "g920_hidpp_codec.hpp"
#include "g920_input_mapping.hpp"
#include "input_snapshot_cache.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

using namespace cross920::hidpp;

int main() {
    const auto expect = [](bool condition) {
        if (!condition) throw std::runtime_error("Cross920 protocol test failed");
    };
    cross920::InputSnapshotCache cache;
    cross920::InputStatePayload snapshot{}, cached{};
    expect(!cache.read(cached, 100));
    snapshot.connected = 1; snapshot.accelerator = 65535; snapshot.buttons = 0x30;
    cache.publish(snapshot, 100);
    expect(cache.read(cached, 150) && cached.accelerator == 65535 && cached.buttons == 0x30);
    expect(!cache.read(cached, 151) && !cached.connected);
    expect(!cache.read(cached, 99));
    cache.invalidate();
    expect(!cache.read(cached, 101));
    snapshot.connected = 0;
    cache.publish(snapshot, 200);
    expect(cache.read(cached, 201) && !cached.connected);
    cross920::ForceStateMailbox forces;
    cross920::WheelStatePayload force{}, sent{};
    force.constant_force_enabled = 1; force.constant_force_magnitude = 100;
    forces.publish(force);
    expect(forces.take(sent, 100) && sent.constant_force_magnitude == 100);
    for (int magnitude = 101; magnitude <= 1000; ++magnitude) {
        force.constant_force_magnitude = magnitude;
        forces.publish(force);
    }
    expect(!forces.take(sent, 109));
    expect(forces.take(sent, 110) && sent.constant_force_magnitude == 1000);
    expect(!forces.take(sent, 120));
    forces.publish(force);
    forces.clear();
    expect(!forces.take(sent, 130));
    using cross920::input::Pedal;
    using cross920::input::pedal_for_usage;
    using cross920::input::normalize_axis;
    expect(pedal_for_usage(0x31, true) == Pedal::accelerator);
    expect(pedal_for_usage(0x32, true) == Pedal::brake);
    expect(pedal_for_usage(0x35, true) == Pedal::clutch);
    expect(pedal_for_usage(0x36, true) == Pedal::none);
    expect(pedal_for_usage(0x32, false) == Pedal::accelerator);
    expect(pedal_for_usage(0x35, false) == Pedal::brake);
    expect(pedal_for_usage(0x36, false) == Pedal::clutch);
    expect(pedal_for_usage(0x30, true) == Pedal::none);
    expect(normalize_axis(255, 0, 255, true) == 0);
    expect(normalize_axis(0, 0, 255, true) == 65535);
    expect(normalize_axis(-1, 0, 255, true) == 65535);
    expect(normalize_axis(300, 0, 255, true) == 0);
    expect(normalize_axis(0, 0, 0, true) == 0);
    expect(normalize_axis(0, -32768, 32767, false) == 32768);
    const std::array<std::uint8_t, 3> request_parameters{0, 1, 2};
    const auto request = make_request(0x12, 2, request_parameters);
    expect(request.size == HIDPP_LONG_SIZE);
    expect(request.bytes[0] == HIDPP_REPORT_LONG);
    expect(request.bytes[1] == 0xFF && request.bytes[2] == 0x12 && request.bytes[3] == 0x21);
    expect(matches_reply(std::span<const std::uint8_t>(request.bytes.data(), request.size), 0x12, 2));

    std::uint8_t error[] = {HIDPP_REPORT_LONG, 0xFF, 0x8F, 0x12, 0x21, 0x09};
    expect(is_error_reply(error, 0x12, 2));
    expect(directinput_force_to_hidpp(10000) == 32767);
    expect(directinput_force_to_hidpp(-10000) == -32767);
    expect(directinput_force_to_hidpp(20000) == 32767);
    expect(percent_to_gain(0) == 0 && percent_to_gain(100) == 65535 && percent_to_gain(200) == 65535);

    const auto constant = constant_effect(3, -32767, 500, 25, {16384, 10, 32767, 20});
    expect(constant.size() == 14 && constant[0] == 3 && constant[1] == 0);
    expect(constant[2] == 0x01 && constant[3] == 0xF4);
    expect(constant[6] == 0x80 && constant[7] == 0x01);
    expect(constant[8] == 128 && constant[11] == 255);

    const auto spring = condition_effect(1, EffectType::spring, -1000, 2000, 0xFFFF, 4000, 50, -25);
    expect(spring.size() == 18 && spring[1] == static_cast<std::uint8_t>(EffectType::spring));
    expect(spring[6] == 0x7F && spring[7] == 0xFF);
    expect(spring[8] == 0xFC && spring[9] == 0x18);

    const auto sine = periodic_effect(0, EffectType::sine, 500, -20, 0, 90, 2000);
    expect(sine.size() == 20 && sine[1] == 0x01 && sine[10] == 0 && sine[11] == 1);

    bool rejected = false;
    try { (void)condition_effect(0, EffectType::constant, 0, 0, 0, 0); }
    catch (const std::invalid_argument&) { rejected = true; }
    expect(rejected);
    rejected = false;
    try {
        std::uint8_t too_large[HIDPP_VERY_LONG_SIZE]{};
        (void)make_request(1, 0, too_large);
    } catch (const std::invalid_argument&) { rejected = true; }
    expect(rejected);

    static_assert(sizeof(cross920::MessageHeader) == 16);
    static_assert(sizeof(cross920::InputStatePayload) == 25);
    std::cout << "Cross920 protocol tests passed\n";
    return 0;
}
