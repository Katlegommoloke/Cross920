#pragma once

#include "g920_hidpp_codec.hpp"
#include "types.hpp"
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class G920Hidpp {
public:
    struct Diagnostics {
        std::uint8_t protocol_major = 0;
        std::uint8_t protocol_minor = 0;
        std::uint8_t feature_index = 0;
        std::uint8_t effect_slots = 0;
        std::uint8_t feature_version = 0;
        std::uint16_t gain = 0;
        std::uint16_t aperture = 0;
    };

    explicit G920Hidpp(const HidDevice& device);
    ~G920Hidpp();

    G920Hidpp(const G920Hidpp&) = delete;
    G920Hidpp& operator=(const G920Hidpp&) = delete;

    bool open();
    void close();
    bool initialize();
    bool is_open() const noexcept { return open_.load(); }
    const std::string& last_error() const noexcept { return last_error_; }
    Diagnostics diagnostics() const;

    bool reset_all();
    bool set_gain_percent(std::uint8_t percent);
    bool set_aperture(std::uint16_t degrees);
    bool set_constant_force(std::int16_t directinput_force);
    bool set_spring(std::int16_t left_coefficient, std::int16_t right_coefficient,
                    std::uint16_t left_saturation, std::uint16_t right_saturation,
                    std::uint16_t deadband = 0, std::int16_t center = 0);
    bool set_damper(std::int16_t left_coefficient, std::int16_t right_coefficient,
                    std::uint16_t left_saturation, std::uint16_t right_saturation);
    bool set_autocenter(std::uint16_t magnitude);
    bool stop_all();
    bool refresh_active_effects();
    bool safe_test();

private:
    struct Reply {
        std::vector<std::uint8_t> bytes;
    };

    bool discover();
    bool send_sync(std::uint8_t feature, std::uint8_t function,
                   const std::vector<std::uint8_t>& parameters,
                   std::vector<std::uint8_t>* response = nullptr);
    bool upload(std::uint8_t& slot, const std::vector<std::uint8_t>& parameters, bool play);
    bool set_state(std::uint8_t slot, cross920::hidpp::EffectState state);
    bool destroy(std::uint8_t& slot);
    void set_error(const std::string& error);
    void io_loop();
    void receive_report(std::uint32_t report_id, const std::uint8_t* report, std::size_t length);
    static void input_report_callback(void* context, IOReturn result, void* sender,
                                      IOHIDReportType type, std::uint32_t report_id,
                                      std::uint8_t* report, CFIndex report_length);

    HidDevice device_;
    std::atomic<bool> open_{false};
    std::atomic<bool> stopping_{false};
    std::thread io_thread_;
    CFRunLoopRef io_run_loop_ = nullptr;
    std::array<std::uint8_t, HIDPP_VERY_LONG_SIZE> input_buffer_{};

    mutable std::mutex diagnostics_mutex_;
    Diagnostics diagnostics_{};
    std::string last_error_;

    std::mutex ready_mutex_;
    std::condition_variable ready_cv_;
    bool io_ready_ = false;

    std::mutex command_mutex_;
    std::mutex reply_mutex_;
    std::condition_variable reply_cv_;
    std::deque<Reply> replies_;

    std::uint8_t feature_index_ = 0;
    std::uint8_t constant_slot_ = 0;
    std::uint8_t spring_slot_ = 0;
    std::uint8_t damper_slot_ = 0;
    std::uint8_t autocenter_slot_ = 0;
};
