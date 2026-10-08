#include "bridge_server.hpp"
#include "ffb_bridge_protocol.hpp"
#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace {
void expect(bool condition) {
    if (!condition) throw std::runtime_error("bridge integration assertion failed");
}

bool transfer(int fd, void* data, std::size_t size, bool sending) {
    auto* bytes = static_cast<unsigned char*>(data);
    std::size_t done = 0;
    while (done < size) {
        const ssize_t count = sending ? send(fd, bytes + done, size - done, 0)
                                      : recv(fd, bytes + done, size - done, 0);
        if (count <= 0) return false;
        done += static_cast<std::size_t>(count);
    }
    return true;
}

int connect_to(std::uint16_t port) {
    sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int attempt = 0; attempt < 50; ++attempt) {
        const int fd = socket(AF_INET, SOCK_STREAM, 0);
        expect(fd >= 0);
        if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) return fd;
        close(fd);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw std::runtime_error("could not connect to bridge");
}

void send_header(int fd, cross920::MessageType type, std::uint32_t size, std::uint32_t sequence) {
    cross920::MessageHeader header{};
    header.type = static_cast<std::uint16_t>(type); header.payload_size = size; header.sequence = sequence;
    expect(transfer(fd, &header, sizeof(header), true));
}

void authenticate(int fd, bool valid) {
    cross920::HelloPayload hello{};
    std::strncpy(hello.client_name, "Cross920 integration test", sizeof(hello.client_name) - 1);
    std::strncpy(hello.auth_token, valid ? CROSS920_AUTH_TOKEN : "incorrect-token", sizeof(hello.auth_token) - 1);
    hello.process_id = 920;
    send_header(fd, cross920::MessageType::hello, sizeof(hello), 1);
    expect(transfer(fd, &hello, sizeof(hello), true));
    cross920::MessageHeader response{}; cross920::HelloAckPayload ack{};
    expect(transfer(fd, &response, sizeof(response), false));
    expect(response.magic == cross920::kProtocolMagic && response.payload_size == sizeof(ack));
    expect(transfer(fd, &ack, sizeof(ack), false));
    expect(ack.accepted == static_cast<std::uint8_t>(valid));
}
}  // namespace

int main() {
    constexpr std::uint16_t port = 29420;
    BridgeServer server(port, false);
    expect(server.start());
    for (int attempt = 0; attempt < 50 && !server.status().listening; ++attempt)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (!server.status().listening) {
        const auto error = server.status().last_error;
        std::cerr << error << '\n';
        server.stop();
        if (error.find("Operation not permitted") != std::string::npos) return 77;
        return 1;
    }

    int fd = connect_to(port);
    authenticate(fd, true);
    send_header(fd, cross920::MessageType::heartbeat, 0, 2);
    send_header(fd, cross920::MessageType::input_state_request, 0, 3);
    cross920::MessageHeader response{}; cross920::InputStatePayload input{};
    expect(transfer(fd, &response, sizeof(response), false));
    expect(response.type == static_cast<std::uint16_t>(cross920::MessageType::input_state_response));
    expect(response.sequence == 3 && response.payload_size == sizeof(input));
    expect(transfer(fd, &input, sizeof(input), false));
    expect(input.connected == 0 && input.pov == -1);
    // A game polls synchronously: small split TCP writes must not add a delayed
    // ACK pause to every frame. Measure many responses, not one lucky packet.
    const auto polling_start = std::chrono::steady_clock::now();
    for (std::uint32_t sequence = 4; sequence < 68; ++sequence) {
        send_header(fd, cross920::MessageType::input_state_request, 0, sequence);
        expect(transfer(fd, &response, sizeof(response), false));
        expect(response.sequence == sequence && response.payload_size == sizeof(input));
        expect(transfer(fd, &input, sizeof(input), false));
    }
    const auto polling_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - polling_start).count() / 64;
    std::cout << "Mean loopback input round trip: " << polling_ms << " ms\n";
    expect(polling_ms < 10);
    close(fd);

    fd = connect_to(port);
    authenticate(fd, false);
    char byte = 0;
    expect(recv(fd, &byte, 1, 0) == 0);
    close(fd);

    fd = connect_to(port);
    authenticate(fd, true);
    send_header(fd, cross920::MessageType::heartbeat, 1, 2);
    expect(recv(fd, &byte, 1, 0) == 0);
    close(fd);

    fd = connect_to(port);
    authenticate(fd, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(cross920::kLeaseTimeoutMs + 250));
    expect(recv(fd, &byte, 1, 0) == 0);
    close(fd);

    server.stop();
    return 0;
}
