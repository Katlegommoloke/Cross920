#include "bridge_client.hpp"
#include <cstring>
#include <ws2tcpip.h>

namespace {
bool send_exact(SOCKET socket_handle, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const char*>(data);
    std::size_t sent = 0;
    while (sent < size) {
        const int chunk = send(socket_handle, bytes + sent, static_cast<int>(size - sent), 0);
        if (chunk <= 0) return false;
        sent += static_cast<std::size_t>(chunk);
    }
    return true;
}

bool recv_exact(SOCKET socket_handle, void* data, std::size_t size) {
    auto* bytes = static_cast<char*>(data);
    std::size_t received = 0;
    while (received < size) {
        const int chunk = recv(socket_handle, bytes + received, static_cast<int>(size - received), 0);
        if (chunk <= 0) return false;
        received += static_cast<std::size_t>(chunk);
    }
    return true;
}

void copy_string(char* destination, std::size_t destination_size, const char* source) {
    if (!destination || destination_size == 0) return;
    const char* value = source ? source : "";
    const std::size_t length = std::strlen(value);
    const std::size_t count = length < destination_size - 1 ? length : destination_size - 1;
    std::memcpy(destination, value, count);
    destination[count] = 0;
}
}  // namespace

void BridgeClient::initialize() {
    if (initialized_) return;
    InitializeCriticalSection(&lock_);
    InitializeCriticalSection(&input_lock_);
    input_cache_.invalidate();
    force_mailbox_.clear();
    socket_ = INVALID_SOCKET;
    hello_sent_ = false;
    sequence_ = 0;
    last_client_name_[0] = 0;
    last_process_id_ = 0;
    heartbeat_thread_ = nullptr;
    heartbeat_stop_event_ = nullptr;
    WSADATA data{};
    initialized_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
}

void BridgeClient::shutdown(bool process_terminating) {
    if (!initialized_) return;
    stop_heartbeat(!process_terminating);
    if (process_terminating) return;
    EnterCriticalSection(&lock_);
    disconnect_locked();
    LeaveCriticalSection(&lock_);
    DeleteCriticalSection(&lock_);
    DeleteCriticalSection(&input_lock_);
    WSACleanup();
    initialized_ = false;
}

bool BridgeClient::send_hello(const char* client_name, std::uint32_t process_id) {
    if (!initialized_) return false;
    EnterCriticalSection(&lock_);
    copy_string(last_client_name_, sizeof(last_client_name_),
                client_name && client_name[0] ? client_name : "Cross920 DirectInput Proxy");
    last_process_id_ = process_id;
    const bool result = ensure_connected_locked() && authenticate_locked();
    if (!result) disconnect_locked();
    LeaveCriticalSection(&lock_);
    if (result) {
        refresh_input_cache();
        start_heartbeat();
    }
    return result;
}

DWORD WINAPI BridgeClient::heartbeat_thread_entry(LPVOID context) {
    return static_cast<BridgeClient*>(context)->heartbeat_loop();
}

DWORD BridgeClient::heartbeat_loop() {
    ULONGLONG last_heartbeat = 0;
    for (;;) {
        HANDLE stop_event = nullptr;
        EnterCriticalSection(&lock_);
        stop_event = heartbeat_stop_event_;
        LeaveCriticalSection(&lock_);
        if (!stop_event || WaitForSingleObject(stop_event, 4) != WAIT_TIMEOUT) {
            break;
        }
        // Keep the authenticated lease alive even while a game is in a menu and
        // has not begun polling its DirectInput device yet.
        const auto now = GetTickCount64();
        if (now - last_heartbeat >= cross920::kHeartbeatIntervalMs) {
            send_authenticated(cross920::MessageType::heartbeat, nullptr, 0, nullptr);
            last_heartbeat = now;
        }
        refresh_input_cache();
        flush_force_state();
    }
    return 0;
}

void BridgeClient::start_heartbeat() {
    if (!initialized_) return;
    EnterCriticalSection(&lock_);
    if (!heartbeat_stop_event_) {
        heartbeat_stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    if (heartbeat_stop_event_ && !heartbeat_thread_) {
        ResetEvent(heartbeat_stop_event_);
        heartbeat_thread_ = CreateThread(nullptr, 0, &BridgeClient::heartbeat_thread_entry,
                                         this, 0, nullptr);
    }
    LeaveCriticalSection(&lock_);
}

void BridgeClient::stop_heartbeat(bool wait_for_exit) {
    HANDLE thread = nullptr;
    HANDLE stop_event = nullptr;
    EnterCriticalSection(&lock_);
    thread = heartbeat_thread_;
    stop_event = heartbeat_stop_event_;
    if (stop_event) SetEvent(stop_event);
    LeaveCriticalSection(&lock_);

    if (thread && wait_for_exit) {
        // Network operations use 250 ms timeouts, so this has a bounded exit.
        WaitForSingleObject(thread, 1000);
    }
    if (!wait_for_exit) return;

    EnterCriticalSection(&lock_);
    if (heartbeat_thread_) {
        CloseHandle(heartbeat_thread_);
        heartbeat_thread_ = nullptr;
    }
    if (heartbeat_stop_event_) {
        CloseHandle(heartbeat_stop_event_);
        heartbeat_stop_event_ = nullptr;
    }
    LeaveCriticalSection(&lock_);
}

bool BridgeClient::send_state(const cross920::WheelStatePayload& state) {
    if (!initialized_) return false;
    EnterCriticalSection(&input_lock_);
    force_mailbox_.publish(state);
    LeaveCriticalSection(&input_lock_);
    return true;
}

bool BridgeClient::send_stop_all() {
    if (!initialized_) return false;
    // Same lock order as flush: no previously queued force can be sent after
    // this stop. Stops bypass the rate limit and discard the pending state.
    EnterCriticalSection(&lock_);
    EnterCriticalSection(&input_lock_);
    force_mailbox_.clear();
    LeaveCriticalSection(&input_lock_);
    const bool ok = send_authenticated(cross920::MessageType::stop_all, nullptr, 0, nullptr);
    LeaveCriticalSection(&lock_);
    return ok;
}

bool BridgeClient::send_heartbeat() {
    // The worker maintains the lease; game polling must never wait on its socket.
    return initialized_;
}

void BridgeClient::flush_force_state() {
    EnterCriticalSection(&lock_);
    cross920::WheelStatePayload state{};
    EnterCriticalSection(&input_lock_);
    const bool pending = force_mailbox_.take(state, GetTickCount64());
    LeaveCriticalSection(&input_lock_);
    if (pending) send_authenticated(cross920::MessageType::apply_wheel_state, &state, sizeof(state), nullptr);
    LeaveCriticalSection(&lock_);
}

bool BridgeClient::request_input_state(cross920::InputStatePayload& state) {
    // Never wait for a network/USB reply on the game's input or physics thread.
    if (!initialized_) { state = {}; return false; }
    EnterCriticalSection(&input_lock_);
    const bool fresh = input_cache_.read(state, GetTickCount64());
    LeaveCriticalSection(&input_lock_);
    return fresh;
}

bool BridgeClient::refresh_input_cache() {
    cross920::InputStatePayload state{};
    const bool ok = send_authenticated(cross920::MessageType::input_state_request, nullptr, 0, &state);
    EnterCriticalSection(&input_lock_);
    if (ok) input_cache_.publish(state, GetTickCount64());
    else input_cache_.invalidate();
    LeaveCriticalSection(&input_lock_);
    return ok;
}

bool BridgeClient::send_authenticated(cross920::MessageType type, const void* payload,
                                      std::uint32_t payload_size, cross920::InputStatePayload* response) {
    if (!initialized_) return false;
    EnterCriticalSection(&lock_);
    bool ok = ensure_connected_locked() && authenticate_locked();
    const std::uint32_t request_sequence = sequence_ + 1;
    if (ok) ok = send_message_locked(type, payload, payload_size);
    if (ok && response) {
        cross920::MessageHeader header{};
        ok = recv_exact(socket_, &header, sizeof(header)) &&
             header.magic == cross920::kProtocolMagic &&
             header.version == cross920::kProtocolVersion &&
             header.type == static_cast<std::uint16_t>(cross920::MessageType::input_state_response) &&
             header.sequence == request_sequence &&
             header.payload_size == sizeof(*response) &&
             recv_exact(socket_, response, sizeof(*response));
    }
    if (!ok) disconnect_locked();
    LeaveCriticalSection(&lock_);
    return ok;
}

bool BridgeClient::ensure_connected_locked() {
    if (socket_ != INVALID_SOCKET) return true;
    socket_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_ == INVALID_SOCKET) return false;
    DWORD timeout_ms = 250;
    const int no_delay = 1;
    setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&no_delay), sizeof(no_delay));
    setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(cross920::kDefaultPort);
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    if (connect(socket_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        disconnect_locked();
        return false;
    }
    return true;
}

bool BridgeClient::authenticate_locked() {
    if (hello_sent_) return true;
    cross920::HelloPayload hello{};
    copy_string(hello.client_name, sizeof(hello.client_name),
                last_client_name_[0] ? last_client_name_ : "Cross920 DirectInput Proxy");
    copy_string(hello.auth_token, sizeof(hello.auth_token), CROSS920_AUTH_TOKEN);
    hello.process_id = last_process_id_ ? last_process_id_ : GetCurrentProcessId();
    if (!send_message_locked(cross920::MessageType::hello, &hello, sizeof(hello))) return false;
    cross920::MessageHeader header{};
    cross920::HelloAckPayload ack{};
    if (!recv_exact(socket_, &header, sizeof(header)) ||
        header.magic != cross920::kProtocolMagic || header.version != cross920::kProtocolVersion ||
        header.type != static_cast<std::uint16_t>(cross920::MessageType::hello_ack) ||
        header.payload_size != sizeof(ack) || !recv_exact(socket_, &ack, sizeof(ack)) || !ack.accepted) return false;
    hello_sent_ = true;
    return true;
}

bool BridgeClient::send_message_locked(cross920::MessageType type, const void* payload,
                                       std::uint32_t payload_size) {
    cross920::MessageHeader header{};
    header.type = static_cast<std::uint16_t>(type);
    header.payload_size = payload_size;
    header.sequence = ++sequence_;
    return send_exact(socket_, &header, sizeof(header)) &&
           (payload_size == 0 || (payload && send_exact(socket_, payload, payload_size)));
}

void BridgeClient::disconnect_locked() {
    if (socket_ != INVALID_SOCKET) {
        closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }
    hello_sent_ = false;
}
