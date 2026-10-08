#include "bridge_server.hpp"
#include "utilities.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace std::chrono_literals;

namespace {

bool recv_exact(int fd, void* buffer, std::size_t size) {
    auto* out = static_cast<std::uint8_t*>(buffer);
    std::size_t received = 0;
    while (received < size) {
        const ssize_t chunk = recv(fd, out + received, size - received, 0);
        if (chunk == 0) return false;
        if (chunk < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        received += static_cast<std::size_t>(chunk);
    }
    return true;
}

bool send_exact(int fd, const void* buffer, std::size_t size) {
    const auto* data = static_cast<const std::uint8_t*>(buffer);
    std::size_t sent = 0;
    while (sent < size) {
        const ssize_t chunk = send(fd, data + sent, size - sent, 0);
        if (chunk <= 0) {
            if (chunk < 0 && errno == EINTR) continue;
            return false;
        }
        sent += static_cast<std::size_t>(chunk);
    }
    return true;
}

void close_socket(int& fd) {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

std::uint8_t centered_force_byte(std::int16_t magnitude) {
    const auto clamped = std::clamp<int>(magnitude, -10000, 10000);
    return static_cast<std::uint8_t>(std::clamp(128 + (clamped * 127) / 10000, 0, 255));
}

}  // namespace

BridgeServer::BridgeServer(std::uint16_t port, bool enable_hardware)
    : port_(port), enable_hardware_(enable_hardware) {
    status_.port = port;
    status_.wheel_name = "Starting G920 service…";
}

BridgeServer::~BridgeServer() { stop(); }

bool BridgeServer::start() {
    if (server_thread_.joinable()) return true;
    stop_requested_.store(false);
    server_thread_ = std::thread(&BridgeServer::server_loop, this);
    return true;
}

void BridgeServer::stop() {
    stop_requested_.store(true);
    if (listen_fd_ >= 0) shutdown(listen_fd_, SHUT_RDWR);
    if (server_thread_.joinable()) server_thread_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    stop_wheel_forces_locked();
    disconnect_wheel_locked();
    status_.listening = false;
    status_.client_connected = false;
}

BridgeServer::Status BridgeServer::status() {
    std::lock_guard<std::mutex> lock(mutex_);
    refresh_input_locked();
    return status_;
}

bool BridgeServer::connect_wheel(bool force_reconnect) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (wheel_ && !force_reconnect) return true;
        if (connecting_) return false;
        connecting_ = true;
        stop_wheel_forces_locked();
        disconnect_wheel_locked();
        status_.wheel_name = force_reconnect ? "Reconnecting G920…" : "Connecting to G920…";
    }

    const auto hidpp_device = device_manager_.find_hidpp_device();
    const auto input_device = device_manager_.find_input_device();
    auto wheel = hidpp_device.is_valid() ? std::make_unique<WheelController>(hidpp_device) : nullptr;
    auto input = input_device.is_valid() ? std::make_unique<G920InputReader>(input_device) : nullptr;
    const bool wheel_ok = wheel && wheel->initialize() && wheel->calibrate();
    const bool input_ok = input && input->open();

    std::lock_guard<std::mutex> lock(mutex_);
    connecting_ = false;
    if (wheel_ok) {
        const auto diagnostics = wheel->diagnostics();
        status_.effect_slots = diagnostics.effect_slots;
        status_.protocol_major = diagnostics.protocol_major;
        status_.protocol_minor = diagnostics.protocol_minor;
        status_.feature_index = diagnostics.feature_index;
        status_.feature_version = diagnostics.feature_version;
        status_.aperture_degrees = diagnostics.aperture;
        status_.wheel_connected = true;
        status_.wheel_name = "Logitech G920";
        status_.last_error.clear();
        wheel_ = std::move(wheel);
    } else {
        status_.wheel_connected = false;
        status_.wheel_name = "No G920 HID++ interface detected";
        if (wheel) status_.last_error = wheel->last_error();
    }
    if (input_ok) input_reader_ = std::move(input);
    status_.input_connected = input_ok;
    refresh_input_locked();
    return wheel_ok;
}

bool BridgeServer::reconnect_wheel() {
    // Reopening an already active IOHIDDevice can leave a queued report carrying
    // the old callback context on recent macOS releases. Treat Reconnect as an
    // idempotent health check while both interfaces are live; a genuinely absent
    // wheel still takes the normal discovery path.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (wheel_ && input_reader_ && status_.wheel_connected && status_.input_connected) {
            refresh_input_locked();
            return true;
        }
    }
    return connect_wheel(false);
}

void BridgeServer::disconnect_wheel_locked() {
    input_reader_.reset();
    wheel_.reset();
    status_.wheel_connected = false;
    status_.input_connected = false;
    status_.input = {};
    have_last_state_ = false;
    last_state_ = {};
}

void BridgeServer::stop_wheel_forces_locked() {
    if (wheel_) wheel_->stop_forces();
    have_last_state_ = false;
    last_state_ = {};
}

void BridgeServer::emergency_stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_wheel_forces_locked();
}

bool BridgeServer::safe_test() {
    std::lock_guard<std::mutex> lock(mutex_);
    return wheel_ && wheel_->safe_test();
}

bool BridgeServer::set_gain_percent(std::uint8_t percent) {
    std::lock_guard<std::mutex> lock(mutex_);
    percent = std::min<std::uint8_t>(100, percent);
    if (!wheel_ || !wheel_->set_gain_percent(percent)) return false;
    status_.gain_percent = percent;
    return true;
}

bool BridgeServer::set_aperture(std::uint16_t degrees) {
    std::lock_guard<std::mutex> lock(mutex_);
    degrees = std::clamp<std::uint16_t>(degrees, 180, 900);
    if (!wheel_ || !wheel_->set_aperture(degrees)) return false;
    status_.aperture_degrees = degrees;
    return true;
}

void BridgeServer::refresh_input_locked() {
    if (!input_reader_) {
        status_.input_connected = false;
        return;
    }
    status_.input = input_reader_->snapshot();
    status_.input_connected = status_.input.connected;
}

void BridgeServer::server_loop() {
    listen_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.last_error = "Could not create the loopback socket: " + std::string(std::strerror(errno));
        return;
    }
    int yes = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port_);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
        listen(listen_fd_, 1) != 0) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status_.last_error = "Could not listen on the Cross920 loopback port: " + std::string(std::strerror(errno));
        }
        close_socket(listen_fd_);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.listening = true;
    }
    if (enable_hardware_) connect_wheel(false);

    while (!stop_requested_.load()) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(listen_fd_, &read_fds);
        timeval timeout{0, 250000};
        const int ready = select(listen_fd_ + 1, &read_fds, nullptr, nullptr, &timeout);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) continue;
        int client = accept(listen_fd_, nullptr, nullptr);
        if (client < 0) continue;
        setsockopt(client, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        {
            std::lock_guard<std::mutex> lock(mutex_);
            status_.client_connected = true;
            status_.client_name = "Authenticating…";
        }
        run_client_session(client);
        close_socket(client);
        std::lock_guard<std::mutex> lock(mutex_);
        status_.client_connected = false;
        status_.client_name.clear();
        stop_wheel_forces_locked();
    }
    close_socket(listen_fd_);
}

void BridgeServer::run_client_session(int client_fd) {
    auto last_message = std::chrono::steady_clock::now();
    bool authenticated = false;
    while (!stop_requested_.load()) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(client_fd, &read_fds);
        timeval timeout{0, 100000};
        const int ready = select(client_fd + 1, &read_fds, nullptr, nullptr, &timeout);
        if (ready < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (ready == 0) {
            if (std::chrono::steady_clock::now() - last_message >
                std::chrono::milliseconds(cross920::kLeaseTimeoutMs)) break;
            continue;
        }
        cross920::MessageHeader header{};
        if (!recv_exact(client_fd, &header, sizeof(header))) break;
        if (header.magic != cross920::kProtocolMagic ||
            header.version != cross920::kProtocolVersion ||
            header.payload_size > cross920::kMaximumPayloadSize ||
            !handle_message(client_fd, header, authenticated)) break;
        last_message = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(mutex_);
        ++status_.packets_received;
    }
}

bool BridgeServer::handle_message(int client_fd, const cross920::MessageHeader& header, bool& authenticated) {
    if (!authenticated && static_cast<cross920::MessageType>(header.type) != cross920::MessageType::hello) {
        return false;
    }
    switch (static_cast<cross920::MessageType>(header.type)) {
        case cross920::MessageType::hello: {
            if (header.payload_size != sizeof(cross920::HelloPayload)) return false;
            cross920::HelloPayload payload{};
            if (!recv_exact(client_fd, &payload, sizeof(payload))) return false;
            payload.client_name[sizeof(payload.client_name) - 1] = 0;
            payload.auth_token[sizeof(payload.auth_token) - 1] = 0;
            const bool accepted = std::strcmp(payload.auth_token, CROSS920_AUTH_TOKEN) == 0;
            authenticated = accepted;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                status_.client_name = accepted ? payload.client_name : "Rejected client";
            }
            return send_hello_ack(client_fd, accepted) && accepted;
        }
        case cross920::MessageType::apply_wheel_state: {
            if (header.payload_size != sizeof(cross920::WheelStatePayload)) return false;
            cross920::WheelStatePayload payload{};
            if (!recv_exact(client_fd, &payload, sizeof(payload))) return false;
            std::lock_guard<std::mutex> lock(mutex_);
            return apply_wheel_state_locked(payload);
        }
        case cross920::MessageType::stop_all:
            if (header.payload_size != 0) return false;
            emergency_stop();
            return true;
        case cross920::MessageType::heartbeat:
            if (header.payload_size != 0) return false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                return !wheel_ || !have_last_state_ || wheel_->refresh_active_forces();
            }
        case cross920::MessageType::input_state_request:
            return header.payload_size == 0 && send_input_state(client_fd, header.sequence);
        default:
            return false;
    }
}

bool BridgeServer::send_hello_ack(int client_fd, bool accepted) {
    cross920::HelloAckPayload payload{};
    payload.accepted = accepted ? 1 : 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        refresh_input_locked();
        payload.wheel_connected = status_.wheel_connected ? 1 : 0;
        payload.input_connected = status_.input_connected ? 1 : 0;
        payload.effect_slots = status_.effect_slots;
        payload.aperture_degrees = status_.aperture_degrees;
        payload.gain_percent = status_.gain_percent;
        std::strncpy(payload.wheel_name, status_.wheel_name.c_str(), sizeof(payload.wheel_name) - 1);
    }
    cross920::MessageHeader header{};
    header.type = static_cast<std::uint16_t>(cross920::MessageType::hello_ack);
    header.payload_size = sizeof(payload);
    return send_exact(client_fd, &header, sizeof(header)) && send_exact(client_fd, &payload, sizeof(payload));
}

bool BridgeServer::send_input_state(int client_fd, std::uint32_t sequence) {
    cross920::InputStatePayload payload{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        refresh_input_locked();
        payload.steering = status_.input.steering;
        payload.accelerator = status_.input.accelerator;
        payload.brake = status_.input.brake;
        payload.clutch = status_.input.clutch;
        payload.pov = status_.input.pov;
        payload.buttons = status_.input.buttons;
        payload.sequence = status_.input.sequence;
        payload.connected = status_.input.connected ? 1 : 0;
    }
    cross920::MessageHeader header{};
    header.type = static_cast<std::uint16_t>(cross920::MessageType::input_state_response);
    header.payload_size = sizeof(payload);
    header.sequence = sequence;
    return send_exact(client_fd, &header, sizeof(header)) && send_exact(client_fd, &payload, sizeof(payload));
}

bool BridgeServer::apply_wheel_state_locked(const cross920::WheelStatePayload& payload) {
    if (!wheel_) return false;
    if (have_last_state_ && std::memcmp(&payload, &last_state_, sizeof(payload)) == 0) return true;

    bool ok = true;
    if (!have_last_state_ || payload.constant_force_enabled != last_state_.constant_force_enabled ||
        payload.constant_force_magnitude != last_state_.constant_force_magnitude) {
        ok = wheel_->set_constant_force(payload.constant_force_enabled
                                            ? centered_force_byte(payload.constant_force_magnitude)
                                            : 128) && ok;
    }
    if (!have_last_state_ || payload.custom_spring_enabled != last_state_.custom_spring_enabled ||
        std::memcmp(&payload.spring_deadband_left, &last_state_.spring_deadband_left, 7) != 0) {
        ok = wheel_->set_custom_spring(
            payload.spring_deadband_left, payload.spring_deadband_right,
            payload.custom_spring_enabled ? payload.spring_k1 : 0,
            payload.custom_spring_enabled ? payload.spring_k2 : 0,
            payload.custom_spring_enabled ? payload.spring_sat1 : 0,
            payload.custom_spring_enabled ? payload.spring_sat2 : 0,
            payload.custom_spring_enabled ? payload.spring_clip : 0) && ok;
    }
    if (!have_last_state_ || payload.damper_enabled != last_state_.damper_enabled ||
        std::memcmp(&payload.damper_force_positive, &last_state_.damper_force_positive, 4) != 0) {
        ok = wheel_->set_damper(
            payload.damper_enabled ? payload.damper_force_positive : 0,
            payload.damper_enabled ? payload.damper_force_negative : 0,
            payload.damper_enabled ? payload.damper_saturation_positive : 0,
            payload.damper_enabled ? payload.damper_saturation_negative : 0) && ok;
    }
    if (!have_last_state_ || payload.autocenter_enabled != last_state_.autocenter_enabled ||
        payload.autocenter_force != last_state_.autocenter_force ||
        payload.autocenter_slope != last_state_.autocenter_slope) {
        if (payload.autocenter_enabled) {
            ok = wheel_->set_autocenter_spring(payload.autocenter_slope, payload.autocenter_slope,
                                                payload.autocenter_force) &&
                 wheel_->enable_autocenter() && ok;
        } else {
            ok = wheel_->disable_autocenter() && ok;
        }
    }
    if (ok) {
        have_last_state_ = true;
        last_state_ = payload;
    } else {
        status_.last_error = wheel_->last_error();
    }
    return ok;
}
