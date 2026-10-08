#pragma once

#include "types.hpp"
#include <CoreFoundation/CoreFoundation.h>
#include <cstdint>
#include <mutex>
#include <string>

struct G920InputState {
    std::uint16_t steering = 32767;
    std::uint16_t accelerator = 0;
    std::uint16_t brake = 0;
    std::uint16_t clutch = 0;
    std::int32_t pov = -1;
    std::uint32_t buttons = 0;
    std::uint64_t sequence = 0;
    bool connected = false;
};

class G920InputReader {
public:
    explicit G920InputReader(const HidDevice& device);
    ~G920InputReader();

    G920InputReader(const G920InputReader&) = delete;
    G920InputReader& operator=(const G920InputReader&) = delete;

    bool open();
    void close();
    G920InputState snapshot();
    const std::string& last_error() const noexcept { return last_error_; }

private:
    static std::uint16_t normalize(IOHIDElementRef element, CFIndex value, bool invert);
    static bool get_value(IOHIDDeviceRef device, IOHIDElementRef element, CFIndex& value);

    HidDevice device_;
    bool open_ = false;
    CFArrayRef elements_ = nullptr;
    bool pedals_have_y_ = false;
    std::uint64_t sequence_ = 0;
    std::string last_error_;
    std::mutex mutex_;
};
