#pragma once

#include "types.hpp"
#include "utilities.hpp"
#include <vector>
#include <memory>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>

class DeviceManager {
public:
    DeviceManager();
    ~DeviceManager();
    
    DeviceManager(const DeviceManager&) = delete;
    DeviceManager& operator=(const DeviceManager&) = delete;
    DeviceManager(DeviceManager&&) = delete;
    DeviceManager& operator=(DeviceManager&&) = delete;
    
    std::vector<HidDevice> list_all_devices();
    std::vector<HidDevice> find_known_wheels();
    HidDevice find_hidpp_device();
    HidDevice find_input_device();
    
    bool is_initialized() const noexcept { return hid_manager_ != nullptr; }
    
private:
    hid_manager_t* hid_manager_;
    
    bool initialize_hid_manager();
    void cleanup_hid_manager();
    
    static device_id_t get_device_property_number(hid_device_t* device, CFStringRef property);
    static bool has_hidpp_long_report_collection(hid_device_t* device);
    static CFStringRef get_device_property_string(hid_device_t* device, CFStringRef property);
    static void copy_devices_to_array(const void* value, void* context);
};
