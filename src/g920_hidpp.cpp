#include "g920_hidpp.hpp"
#include "constants.hpp"
#include "utilities.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

using namespace std::chrono_literals;

G920Hidpp::G920Hidpp(const HidDevice& device) : device_(device) {}

G920Hidpp::~G920Hidpp() {
    close();
}

void G920Hidpp::set_error(const std::string& error) {
    std::lock_guard<std::mutex> lock(diagnostics_mutex_);
    last_error_ = error;
    Logger::error(error);
}

G920Hidpp::Diagnostics G920Hidpp::diagnostics() const {
    std::lock_guard<std::mutex> lock(diagnostics_mutex_);
    return diagnostics_;
}

bool G920Hidpp::open() {
    if (open_.load()) return true;
    if (!device_.is_hidpp_long_collection()) {
        set_error("The Logitech G920 HID++ long-report collection was not found");
        return false;
    }

    const IOReturn result = IOHIDDeviceOpen(device_.hid_device, kIOHIDOptionsTypeNone);
    if (result != kIOReturnSuccess) {
        set_error("Could not open the G920 HID++ interface (IOReturn " + std::to_string(result) + ")");
        return false;
    }

    stopping_.store(false);
    io_thread_ = std::thread(&G920Hidpp::io_loop, this);
    {
        std::unique_lock<std::mutex> lock(ready_mutex_);
        if (!ready_cv_.wait_for(lock, 2s, [this] { return io_ready_; })) {
            set_error("Timed out starting the G920 HID run loop");
            close();
            return false;
        }
    }
    open_.store(true);
    return true;
}

void G920Hidpp::close() {
    const bool had_thread = io_thread_.joinable();
    if (!open_.load() && !had_thread) return;

    if (open_.load()) stop_all();
    open_.store(false);
    stopping_.store(true);
    if (io_run_loop_) CFRunLoopStop(io_run_loop_);
    reply_cv_.notify_all();
    if (io_thread_.joinable()) io_thread_.join();
    IOHIDDeviceClose(device_.hid_device, kIOHIDOptionsTypeNone);

    std::lock_guard<std::mutex> lock(ready_mutex_);
    io_ready_ = false;
}

void G920Hidpp::io_loop() {
    io_run_loop_ = CFRunLoopGetCurrent();
    CFRetain(io_run_loop_);
    IOHIDDeviceRegisterInputReportCallback(device_.hid_device, input_buffer_.data(),
                                            input_buffer_.size(), input_report_callback, this);
    IOHIDDeviceScheduleWithRunLoop(device_.hid_device, io_run_loop_, kCFRunLoopDefaultMode);
    {
        std::lock_guard<std::mutex> lock(ready_mutex_);
        io_ready_ = true;
    }
    ready_cv_.notify_all();

    while (!stopping_.load()) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }

    // Remove the callback before the object (and its mutexes) can be destroyed.
    // IOHID may otherwise retain one final report delivery after unscheduling,
    // which is especially easy to hit when the user presses Reconnect repeatedly.
    IOHIDDeviceRegisterInputReportCallback(device_.hid_device, input_buffer_.data(),
                                            input_buffer_.size(), nullptr, nullptr);
    IOHIDDeviceUnscheduleFromRunLoop(device_.hid_device, io_run_loop_, kCFRunLoopDefaultMode);
    CFRelease(io_run_loop_);
    io_run_loop_ = nullptr;
}

void G920Hidpp::input_report_callback(void* context, IOReturn result, void* sender,
                                      IOHIDReportType type, std::uint32_t report_id,
                                      std::uint8_t* report, CFIndex report_length) {
    (void)sender;
    (void)type;
    if (result != kIOReturnSuccess || !context || report_length <= 0) return;
    static_cast<G920Hidpp*>(context)->receive_report(report_id, report,
                                                      static_cast<std::size_t>(report_length));
}

void G920Hidpp::receive_report(std::uint32_t report_id, const std::uint8_t* report,
                               std::size_t length) {
    Reply reply;
    if (length > 0 && report[0] == report_id) {
        reply.bytes.assign(report, report + length);
    } else {
        reply.bytes.reserve(length + 1);
        reply.bytes.push_back(static_cast<std::uint8_t>(report_id));
        reply.bytes.insert(reply.bytes.end(), report, report + length);
    }
    if (reply.bytes.empty() ||
        (reply.bytes[0] != HIDPP_REPORT_LONG && reply.bytes[0] != HIDPP_REPORT_VERY_LONG)) return;

    {
        std::lock_guard<std::mutex> lock(reply_mutex_);
        if (replies_.size() >= 32) replies_.pop_front();
        replies_.push_back(std::move(reply));
    }
    reply_cv_.notify_all();
}

bool G920Hidpp::send_sync(std::uint8_t feature, std::uint8_t function,
                          const std::vector<std::uint8_t>& parameters,
                          std::vector<std::uint8_t>* response) {
    if (!open_.load()) return false;
    std::lock_guard<std::mutex> command_lock(command_mutex_);

    cross920::hidpp::Request request;
    try {
        request = cross920::hidpp::make_request(feature, function, parameters);
    } catch (const std::exception& exception) {
        set_error(exception.what());
        return false;
    }

    {
        std::lock_guard<std::mutex> reply_lock(reply_mutex_);
        replies_.clear();
    }

    const std::uint8_t report_id = request.bytes[0];
    IOReturn result = IOHIDDeviceSetReport(device_.hid_device, kIOHIDReportTypeOutput,
                                            report_id, request.bytes.data(), request.size);
    if (result != kIOReturnSuccess) {
        result = IOHIDDeviceSetReport(device_.hid_device, kIOHIDReportTypeFeature,
                                      report_id, request.bytes.data(), request.size);
    }
    if (result != kIOReturnSuccess) {
        set_error("G920 HID++ write failed (IOReturn " + std::to_string(result) + ")");
        return false;
    }

    const auto deadline = std::chrono::steady_clock::now() + 800ms;
    std::unique_lock<std::mutex> lock(reply_mutex_);
    while (!stopping_.load()) {
        for (auto it = replies_.begin(); it != replies_.end(); ++it) {
            const auto report = std::span<const std::uint8_t>(it->bytes);
            if (cross920::hidpp::is_error_reply(report, feature, function)) {
                const auto error_code = it->bytes.size() > 5 ? it->bytes[5] : 0xFF;
                replies_.erase(it);
                lock.unlock();
                set_error("G920 returned HID++ error 0x" + std::to_string(error_code));
                return false;
            }
            if (cross920::hidpp::matches_reply(report, feature, function)) {
                if (response) *response = it->bytes;
                replies_.erase(it);
                return true;
            }
        }
        if (reply_cv_.wait_until(lock, deadline) == std::cv_status::timeout) break;
    }

    lock.unlock();
    set_error("Timed out waiting for a G920 HID++ response");
    return false;
}

bool G920Hidpp::discover() {
    std::vector<std::uint8_t> response;
    if (!send_sync(0, 1, {0, 0, 0x5A}, &response) || response.size() < 7) return false;
    {
        std::lock_guard<std::mutex> lock(diagnostics_mutex_);
        diagnostics_.protocol_major = response[4];
        diagnostics_.protocol_minor = response[5];
    }

    if (!send_sync(0, 0,
                   {static_cast<std::uint8_t>(G920_FFB_FEATURE_ID >> 8),
                    static_cast<std::uint8_t>(G920_FFB_FEATURE_ID & 0xFF)},
                   &response) || response.size() < 7 || response[4] == 0) {
        set_error("G920 force-feedback feature 0x8123 is unavailable");
        return false;
    }
    feature_index_ = response[4];
    {
        std::lock_guard<std::mutex> lock(diagnostics_mutex_);
        diagnostics_.feature_index = feature_index_;
        diagnostics_.feature_version = response[6];
    }

    if (!send_sync(feature_index_, 0, {}, &response) || response.size() < 5) return false;
    {
        std::lock_guard<std::mutex> lock(diagnostics_mutex_);
        diagnostics_.effect_slots = response[4] > 0 ? static_cast<std::uint8_t>(response[4] - 1) : 0;
    }

    if (send_sync(feature_index_, 7, {}, &response) && response.size() >= 8) {
        std::lock_guard<std::mutex> lock(diagnostics_mutex_);
        diagnostics_.gain = static_cast<std::uint16_t>((response[4] << 8) | response[5]);
    }
    if (send_sync(feature_index_, 5, {}, &response) && response.size() >= 6) {
        std::lock_guard<std::mutex> lock(diagnostics_mutex_);
        diagnostics_.aperture = static_cast<std::uint16_t>((response[4] << 8) | response[5]);
    }
    return true;
}

bool G920Hidpp::initialize() {
    if (!open() || !discover() || !reset_all()) return false;
    return set_gain_percent(DEFAULT_GAME_GAIN_PERCENT);
}

bool G920Hidpp::reset_all() {
    if (!send_sync(feature_index_, 1, {})) return false;
    constant_slot_ = spring_slot_ = damper_slot_ = autocenter_slot_ = 0;
    return true;
}

bool G920Hidpp::set_gain_percent(std::uint8_t percent) {
    const auto gain = cross920::hidpp::percent_to_gain(percent);
    const std::vector<std::uint8_t> parameters{
        static_cast<std::uint8_t>(gain >> 8), static_cast<std::uint8_t>(gain & 0xFF), 0, 0};
    if (!send_sync(feature_index_, 8, parameters)) return false;
    std::lock_guard<std::mutex> lock(diagnostics_mutex_);
    diagnostics_.gain = gain;
    return true;
}

bool G920Hidpp::set_aperture(std::uint16_t degrees) {
    degrees = std::clamp<std::uint16_t>(degrees, 180, 900);
    if (!send_sync(feature_index_, 6,
                   {static_cast<std::uint8_t>(degrees >> 8),
                    static_cast<std::uint8_t>(degrees & 0xFF)})) return false;
    std::lock_guard<std::mutex> lock(diagnostics_mutex_);
    diagnostics_.aperture = degrees;
    return true;
}

bool G920Hidpp::upload(std::uint8_t& slot, const std::vector<std::uint8_t>& parameters, bool play) {
    const bool is_new = slot == 0;
    std::vector<std::uint8_t> response;
    if (!send_sync(feature_index_, 2, parameters, &response) || response.size() < 5) return false;
    if (slot == 0) slot = response[4];
    return slot != 0 && (!play || !is_new || set_state(slot, cross920::hidpp::EffectState::play));
}

bool G920Hidpp::set_state(std::uint8_t slot, cross920::hidpp::EffectState state) {
    return slot != 0 && send_sync(feature_index_, 3, {slot, static_cast<std::uint8_t>(state)});
}

bool G920Hidpp::destroy(std::uint8_t& slot) {
    if (slot == 0) return true;
    const auto old_slot = slot;
    slot = 0;
    return send_sync(feature_index_, 4, {old_slot});
}

bool G920Hidpp::set_constant_force(std::int16_t directinput_force) {
    if (directinput_force == 0) return destroy(constant_slot_);
    const auto force = cross920::hidpp::directinput_force_to_hidpp(directinput_force);
    const auto parameters = cross920::hidpp::constant_effect(constant_slot_, force);
    return upload(constant_slot_, parameters, true);
}

bool G920Hidpp::set_spring(std::int16_t left_coefficient, std::int16_t right_coefficient,
                           std::uint16_t left_saturation, std::uint16_t right_saturation,
                           std::uint16_t deadband, std::int16_t center) {
    if (left_coefficient == 0 && right_coefficient == 0) return destroy(spring_slot_);
    const auto parameters = cross920::hidpp::condition_effect(
        spring_slot_, cross920::hidpp::EffectType::spring, left_coefficient, right_coefficient,
        left_saturation, right_saturation, deadband, center);
    return upload(spring_slot_, parameters, true);
}

bool G920Hidpp::set_damper(std::int16_t left_coefficient, std::int16_t right_coefficient,
                           std::uint16_t left_saturation, std::uint16_t right_saturation) {
    if (left_coefficient == 0 && right_coefficient == 0) return destroy(damper_slot_);
    const auto parameters = cross920::hidpp::condition_effect(
        damper_slot_, cross920::hidpp::EffectType::damper, left_coefficient, right_coefficient,
        left_saturation, right_saturation);
    return upload(damper_slot_, parameters, true);
}

bool G920Hidpp::set_autocenter(std::uint16_t magnitude) {
    if (magnitude == 0) return destroy(autocenter_slot_);
    const auto coefficient = static_cast<std::int16_t>(magnitude / 4);
    const auto parameters = cross920::hidpp::condition_effect(
        autocenter_slot_, cross920::hidpp::EffectType::spring, coefficient, coefficient,
        magnitude, magnitude, 0, 0, true, FORCE_WATCHDOG_DURATION_MS);
    return upload(autocenter_slot_, parameters, false);
}

bool G920Hidpp::stop_all() {
    if (!open_.load() || feature_index_ == 0) return true;
    return reset_all();
}

bool G920Hidpp::refresh_active_effects() {
    bool ok = true;
    for (const auto slot : {constant_slot_, spring_slot_, damper_slot_, autocenter_slot_}) {
        if (slot != 0) ok = set_state(slot, cross920::hidpp::EffectState::play) && ok;
    }
    return ok;
}

bool G920Hidpp::safe_test() {
    if (!reset_all()) return false;
    std::uint8_t slot = 0;
    const auto parameters = cross920::hidpp::periodic_effect(
        0, cross920::hidpp::EffectType::sine, SAFE_TEST_MAGNITUDE, 0, 50, 0,
        SAFE_TEST_DURATION_MS);
    const bool started = upload(slot, parameters, true);
    if (started) std::this_thread::sleep_for(std::chrono::milliseconds(SAFE_TEST_DURATION_MS));
    bool stop_ok = true;
    bool destroy_ok = true;
    if (slot != 0) {
        stop_ok = set_state(slot, cross920::hidpp::EffectState::stop);
        destroy_ok = destroy(slot);
    }
    const bool reset = reset_all();
    return started && stop_ok && destroy_ok && reset;
}
