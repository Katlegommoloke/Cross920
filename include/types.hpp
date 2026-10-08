#pragma once

#include <array>
#include <cstdint>
#include <IOKit/hid/IOHIDDevice.h>
#include <IOKit/hid/IOHIDManager.h>
#include "constants.hpp"

using device_id_t = std::uint32_t;
using hid_device_t = __IOHIDDevice;
using hid_manager_t = __IOHIDManager;

struct HidDevice {
    device_id_t vendor_id = 0;
    device_id_t product_id = 0;
    device_id_t device_id = 0;
    device_id_t usage_page = 0;
    device_id_t usage = 0;
    bool has_hidpp_long_reports = false;
    hid_device_t* hid_device = nullptr;
    
    HidDevice() = default;
    HidDevice(device_id_t vid, device_id_t pid, device_id_t did,
              device_id_t page, device_id_t device_usage, bool hidpp_long_reports,
              hid_device_t* device)
        : vendor_id(vid), product_id(pid), device_id(did), usage_page(page),
          usage(device_usage), has_hidpp_long_reports(hidpp_long_reports), hid_device(device) {}
    
    bool is_valid() const noexcept { return hid_device != nullptr; }
    bool is_g920() const noexcept { return device_id == G920_DEVICE_ID; }
    bool is_hidpp_long_collection() const noexcept {
        return is_g920() && (has_hidpp_long_reports ||
               (usage_page == G920_HIDPP_USAGE_PAGE && usage == G920_HIDPP_LONG_USAGE));
    }
};

static const std::array<device_id_t, 1> KNOWN_WHEEL_IDS = {G920_DEVICE_ID};
