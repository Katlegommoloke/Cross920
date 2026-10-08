#pragma once

#include "ffb_bridge_protocol.hpp"
#include "input_snapshot_cache.hpp"
#include <winsock2.h>
#include <windows.h>

class BridgeClient {
public:
    void initialize();
    void shutdown(bool process_terminating = false);

    bool send_hello(const char* client_name, std::uint32_t process_id);
    bool send_state(const cross920::WheelStatePayload& state);
    bool send_stop_all();
    bool send_heartbeat();
    bool request_input_state(cross920::InputStatePayload& state);

private:
    static DWORD WINAPI heartbeat_thread_entry(LPVOID context);
    DWORD heartbeat_loop();
    void start_heartbeat();
    void stop_heartbeat(bool wait_for_exit);
    bool ensure_connected_locked();
    bool authenticate_locked();
    bool refresh_input_cache();
    void flush_force_state();
    bool send_authenticated(cross920::MessageType type, const void* payload,
                            std::uint32_t payload_size, cross920::InputStatePayload* response);
    bool send_message_locked(cross920::MessageType type, const void* payload, std::uint32_t payload_size);
    void disconnect_locked();

    CRITICAL_SECTION lock_;
    CRITICAL_SECTION input_lock_;
    cross920::InputSnapshotCache input_cache_;
    cross920::ForceStateMailbox force_mailbox_;
    SOCKET socket_;
    bool hello_sent_;
    char last_client_name_[64];
    std::uint32_t last_process_id_;
    std::uint32_t sequence_;
    bool initialized_;
    HANDLE heartbeat_thread_;
    HANDLE heartbeat_stop_event_;
};
