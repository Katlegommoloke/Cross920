#include "device.hpp"
#include "g920_hidpp.hpp"
#include <iostream>

int main() {
    DeviceManager manager;
    const auto device = manager.find_hidpp_device();
    if (!device.is_valid()) {
        std::cerr << "G920 found, but its nested HID++ long-report collection was not detected\n";
        return 2;
    }

    std::cout << "G920 HID++ descriptor detected (usage page 0x" << std::hex
              << device.usage_page << ", usage 0x" << device.usage << std::dec << ")\n";
    G920Hidpp wheel(device);
    if (!wheel.initialize()) {
        std::cerr << "HID++ initialization failed: " << wheel.last_error() << '\n';
        return 3;
    }

    const auto diagnostics = wheel.diagnostics();
    std::cout << "HID++ " << unsigned(diagnostics.protocol_major) << '.'
              << unsigned(diagnostics.protocol_minor)
              << ", feature index " << unsigned(diagnostics.feature_index)
              << ", feature version " << unsigned(diagnostics.feature_version)
              << ", effect slots " << unsigned(diagnostics.effect_slots)
              << ", aperture " << diagnostics.aperture << " degrees\n";
    return wheel.stop_all() ? 0 : 4;
}
