#include "device.hpp"
#include "g920_input.hpp"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <map>
#include <thread>

// Read-only: never initializes the HID++ controller or starts a motor effect.
int main(int argc, char** argv) {
    const int seconds = argc == 2 ? std::atoi(argv[1]) : 0;
    if (seconds < 0 || seconds > 60) return 2;
    DeviceManager manager;
    const auto device = manager.find_input_device();
    if (!device.is_valid()) return 1;
    G920InputReader reader(device);
    if (!reader.open()) { std::cerr << reader.last_error() << '\n'; return 1; }
    CFArrayRef elements = IOHIDDeviceCopyMatchingElements(device.hid_device, nullptr, 0);
    if (!elements) return 1;
    std::map<std::uint32_t, CFIndex> previous;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    bool first = true;
    do {
        bool changed = first;
        for (CFIndex i = 0; i < CFArrayGetCount(elements); ++i) {
            auto element = static_cast<IOHIDElementRef>(const_cast<void*>(CFArrayGetValueAtIndex(elements, i)));
            const auto type = IOHIDElementGetType(element);
            const auto page = IOHIDElementGetUsagePage(element);
            const auto usage = IOHIDElementGetUsage(element);
            if (type != kIOHIDElementTypeInput_Misc && type != kIOHIDElementTypeInput_Button && type != kIOHIDElementTypeInput_Axis) continue;
            if (page != 1 && page != 9) continue;
            IOHIDValueRef value = nullptr;
            if (IOHIDDeviceGetValue(device.hid_device, element, &value) != kIOReturnSuccess || !value) continue;
            const auto raw = IOHIDValueGetIntegerValue(value);
            const auto cookie = static_cast<std::uint32_t>(IOHIDElementGetCookie(element));
            const auto threshold = usage == 0x30 && page == 1 ? 200 : 0;
            if (first || std::abs(raw - previous[cookie]) > threshold) {
                changed = true;
                std::cout << "page=0x" << std::hex << page << " usage=0x" << usage << std::dec
                          << " raw=" << raw << " min=" << IOHIDElementGetLogicalMin(element)
                          << " max=" << IOHIDElementGetLogicalMax(element) << '\n';
                previous[cookie] = raw;
            }
        }
        const auto state = reader.snapshot();
        if (changed) std::cout << "Mapped: steer=" << state.steering << " gas=" << state.accelerator
                            << " brake=" << state.brake << " clutch=" << state.clutch
                            << " buttons=0x" << std::hex << state.buttons << std::dec << " pov=" << state.pov << '\n';
        std::cout.flush();
        first = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    } while (std::chrono::steady_clock::now() < end);
    CFRelease(elements);
    return 0;
}
