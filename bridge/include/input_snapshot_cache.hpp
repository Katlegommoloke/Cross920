#pragma once
#include "ffb_bridge_protocol.hpp"
#include <cstdint>

namespace cross920 {
// Caller supplies synchronization and a monotonic millisecond clock.
class InputSnapshotCache {
public:
    void publish(const InputStatePayload& state, std::uint64_t now) {
        state_ = state; timestamp_ = now; valid_ = true;
    }
    void invalidate() { valid_ = false; }
    bool read(InputStatePayload& state, std::uint64_t now) const {
        state = {};
        if (!valid_ || now < timestamp_ || now - timestamp_ > 50) return false;
        state = state_;
        return true;
    }
private:
    InputStatePayload state_{};
    std::uint64_t timestamp_ = 0;
    bool valid_ = false;
};

// Bounded latest-value mailbox: fast game updates never create a growing queue.
class ForceStateMailbox {
public:
    void publish(const WheelStatePayload& state) { state_ = state; pending_ = true; }
    void clear() { pending_ = false; sent_ = false; }
    bool take(WheelStatePayload& state, std::uint64_t now) {
        if (!pending_ || (sent_ && now - last_sent_ < 10)) return false;
        state = state_; pending_ = false; sent_ = true; last_sent_ = now;
        return true;
    }
private:
    WheelStatePayload state_{};
    std::uint64_t last_sent_ = 0;
    bool pending_ = false;
    bool sent_ = false;
};
}
