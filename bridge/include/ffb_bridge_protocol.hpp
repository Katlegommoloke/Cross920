#pragma once

#include <cstddef>
#include <cstdint>

#ifndef CROSS920_AUTH_TOKEN
#define CROSS920_AUTH_TOKEN "cross920-development-token"
#endif

namespace cross920 {

constexpr std::uint32_t kProtocolMagic = 0x30323943;  // "C920" little-endian
constexpr std::uint16_t kProtocolVersion = 1;
constexpr std::uint16_t kDefaultPort = 28420;
constexpr std::uint32_t kMaximumPayloadSize = 4096;
constexpr std::uint32_t kHeartbeatIntervalMs = 100;
constexpr std::uint32_t kLeaseTimeoutMs = 500;

enum class MessageType : std::uint16_t {
    hello = 1,
    hello_ack = 2,
    apply_wheel_state = 10,
    stop_all = 11,
    heartbeat = 12,
    input_state_request = 20,
    input_state_response = 21,
};

#pragma pack(push, 1)

struct MessageHeader {
    std::uint32_t magic = kProtocolMagic;
    std::uint16_t version = kProtocolVersion;
    std::uint16_t type = 0;
    std::uint32_t payload_size = 0;
    std::uint32_t sequence = 0;
};

struct HelloPayload {
    char client_name[64] = {0};
    char auth_token[33] = {0};
    std::uint32_t process_id = 0;
};

struct HelloAckPayload {
    std::uint8_t accepted = 0;
    std::uint8_t wheel_connected = 0;
    std::uint8_t input_connected = 0;
    std::uint8_t synthetic_input_available = 1;
    std::uint16_t server_port = kDefaultPort;
    std::uint16_t aperture_degrees = 900;
    std::uint8_t effect_slots = 0;
    std::uint8_t gain_percent = 50;
    char wheel_name[64] = {0};
};

// Aggregated DirectInput state. Periodic and ramp effects are sampled by the
// proxy; condition effects remain native G920 hardware effects.
struct WheelStatePayload {
    std::uint8_t autocenter_enabled = 0;
    std::uint8_t autocenter_force = 0;
    std::uint8_t autocenter_slope = 0;
    std::uint8_t custom_spring_enabled = 0;
    std::uint8_t spring_deadband_left = 0;
    std::uint8_t spring_deadband_right = 0;
    std::uint8_t spring_k1 = 0;
    std::uint8_t spring_k2 = 0;
    std::uint8_t spring_sat1 = 0;
    std::uint8_t spring_sat2 = 0;
    std::uint8_t spring_clip = 0;
    std::uint8_t damper_enabled = 0;
    std::uint8_t damper_force_positive = 0;
    std::uint8_t damper_force_negative = 0;
    std::uint8_t damper_saturation_positive = 0;
    std::uint8_t damper_saturation_negative = 0;
    std::uint8_t constant_force_enabled = 0;
    std::int16_t constant_force_magnitude = 0;
};

struct InputStatePayload {
    std::uint16_t steering = 32767;
    std::uint16_t accelerator = 0;
    std::uint16_t brake = 0;
    std::uint16_t clutch = 0;
    std::int32_t pov = -1;
    std::uint32_t buttons = 0;
    std::uint64_t sequence = 0;
    std::uint8_t connected = 0;
};

#pragma pack(pop)

static_assert(sizeof(MessageHeader) == 16, "Unexpected MessageHeader size");
static_assert(sizeof(InputStatePayload) == 25, "Unexpected InputStatePayload size");

template <typename T>
constexpr std::size_t payload_size() { return sizeof(T); }

}  // namespace cross920
