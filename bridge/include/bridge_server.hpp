#pragma once

#include "device.hpp"
#include "ffb_bridge_protocol.hpp"
#include "g920_input.hpp"
#include "wheel.hpp"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class BridgeServer {
public:
    struct Status {
        bool listening = false;
        bool client_connected = false;
        bool wheel_connected = false;
        bool input_connected = false;
        std::uint16_t port = cross920::kDefaultPort;
        std::string client_name;
        std::string wheel_name;
        std::string last_error;
        std::uint64_t packets_received = 0;
        std::uint8_t effect_slots = 0;
        std::uint8_t protocol_major = 0;
        std::uint8_t protocol_minor = 0;
        std::uint8_t feature_index = 0;
        std::uint8_t feature_version = 0;
        std::uint16_t aperture_degrees = 0;
        std::uint8_t gain_percent = 50;
        G920InputState input{};
    };

    explicit BridgeServer(std::uint16_t port = cross920::kDefaultPort, bool enable_hardware = true);
    ~BridgeServer();

    bool start();
    void stop();
    bool reconnect_wheel();
    bool safe_test();
    bool set_gain_percent(std::uint8_t percent);
    bool set_aperture(std::uint16_t degrees);
    void emergency_stop();
    Status status();

private:
    bool connect_wheel(bool force_reconnect);
    void disconnect_wheel_locked();
    void stop_wheel_forces_locked();
    void refresh_input_locked();
    void server_loop();
    void run_client_session(int client_fd);
    bool handle_message(int client_fd, const cross920::MessageHeader& header, bool& authenticated);
    bool send_hello_ack(int client_fd, bool accepted);
    bool send_input_state(int client_fd, std::uint32_t sequence);
    bool apply_wheel_state_locked(const cross920::WheelStatePayload& payload);

    std::uint16_t port_;
    bool enable_hardware_;
    mutable std::mutex mutex_;
    std::atomic<bool> stop_requested_{false};
    std::thread server_thread_;
    int listen_fd_ = -1;
    DeviceManager device_manager_;
    std::unique_ptr<WheelController> wheel_;
    std::unique_ptr<G920InputReader> input_reader_;
    bool connecting_ = false;
    bool have_last_state_ = false;
    cross920::WheelStatePayload last_state_{};
    Status status_{};
};
