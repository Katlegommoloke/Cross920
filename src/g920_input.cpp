#include "g920_input.hpp"
#include "g920_input_mapping.hpp"
#include <IOKit/hid/IOHIDKeys.h>
#include <algorithm>
#include <cmath>

G920InputReader::G920InputReader(const HidDevice& device) : device_(device) {}

G920InputReader::~G920InputReader() {
    close();
}

bool G920InputReader::open() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (open_) return true;
    if (!device_.is_g920() || device_.usage_page != kHIDPage_GenericDesktop) {
        last_error_ = "The G920 joystick collection was not found";
        return false;
    }
    const IOReturn result = IOHIDDeviceOpen(device_.hid_device, kIOHIDOptionsTypeNone);
    if (result != kIOReturnSuccess) {
        last_error_ = "Could not open the G920 input collection (IOReturn " + std::to_string(result) + ")";
        return false;
    }
    elements_ = IOHIDDeviceCopyMatchingElements(device_.hid_device, nullptr, kIOHIDOptionsTypeNone);
    if (!elements_) {
        IOHIDDeviceClose(device_.hid_device, kIOHIDOptionsTypeNone);
        last_error_ = "The G920 reported no input elements";
        return false;
    }
    pedals_have_y_ = false;
    for (CFIndex index = 0; index < CFArrayGetCount(elements_); ++index) {
        auto element = static_cast<IOHIDElementRef>(const_cast<void*>(CFArrayGetValueAtIndex(elements_, index)));
        const auto type = IOHIDElementGetType(element);
        if ((type == kIOHIDElementTypeInput_Axis || type == kIOHIDElementTypeInput_Misc) &&
            IOHIDElementGetUsagePage(element) == kHIDPage_GenericDesktop &&
            IOHIDElementGetUsage(element) == kHIDUsage_GD_Y) pedals_have_y_ = true;
    }
    open_ = true;
    return true;
}

void G920InputReader::close() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (elements_) {
        CFRelease(elements_);
        elements_ = nullptr;
    }
    if (open_) IOHIDDeviceClose(device_.hid_device, kIOHIDOptionsTypeNone);
    open_ = false;
}

bool G920InputReader::get_value(IOHIDDeviceRef device, IOHIDElementRef element, CFIndex& value) {
    IOHIDValueRef hid_value = nullptr;
    if (IOHIDDeviceGetValue(device, element, &hid_value) != kIOReturnSuccess || !hid_value) return false;
    value = IOHIDValueGetIntegerValue(hid_value);
    return true;
}

std::uint16_t G920InputReader::normalize(IOHIDElementRef element, CFIndex value, bool invert) {
    const auto minimum = IOHIDElementGetLogicalMin(element);
    const auto maximum = IOHIDElementGetLogicalMax(element);
    return cross920::input::normalize_axis(value, minimum, maximum, invert);
}

G920InputState G920InputReader::snapshot() {
    std::lock_guard<std::mutex> lock(mutex_);
    G920InputState state{};
    state.sequence = ++sequence_;
    state.connected = open_ && elements_;
    if (!state.connected) return state;

    const CFIndex count = CFArrayGetCount(elements_);
    unsigned slider_index = 0;
    for (CFIndex index = 0; index < count; ++index) {
        auto element = static_cast<IOHIDElementRef>(const_cast<void*>(CFArrayGetValueAtIndex(elements_, index)));
        const auto type = IOHIDElementGetType(element);
        if (type != kIOHIDElementTypeInput_Misc && type != kIOHIDElementTypeInput_Button &&
            type != kIOHIDElementTypeInput_Axis && type != kIOHIDElementTypeInput_ScanCodes) continue;

        CFIndex raw = 0;
        if (!get_value(device_.hid_device, element, raw)) continue;
        const auto page = IOHIDElementGetUsagePage(element);
        const auto usage = IOHIDElementGetUsage(element);

        if (page == kHIDPage_GenericDesktop) {
            const auto pedal = cross920::input::pedal_for_usage(usage, pedals_have_y_);
            if (pedal != cross920::input::Pedal::none) {
                const auto value = normalize(element, raw, true);
                if (pedal == cross920::input::Pedal::accelerator) state.accelerator = value;
                else if (pedal == cross920::input::Pedal::brake) state.brake = value;
                else if (usage != kHIDUsage_GD_Slider || slider_index++ == 0) state.clutch = value;
                continue;
            }
            switch (usage) {
                case kHIDUsage_GD_X:
                    state.steering = normalize(element, raw, false);
                    break;
                case kHIDUsage_GD_Hatswitch: {
                    const auto minimum = IOHIDElementGetLogicalMin(element);
                    const auto maximum = IOHIDElementGetLogicalMax(element);
                    if (raw < minimum || raw > maximum || maximum - minimum > 8) state.pov = -1;
                    else state.pov = static_cast<std::int32_t>(((raw - minimum) % 8) * 4500);
                    break;
                }
                default:
                    break;
            }
        } else if (page == kHIDPage_Button && usage >= 1 && usage <= 32) {
            if (raw != 0) state.buttons |= (1U << (usage - 1));
        }
    }
    return state;
}
