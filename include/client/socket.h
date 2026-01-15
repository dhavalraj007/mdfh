#pragma once

#include <string>
#include <cstdint>
#include <vector>
#include <atomic>

namespace mdfh
{
    class MarketDataSocket
    {
    public:
        MarketDataSocket();
        ~MarketDataSocket();

        MarketDataSocket(const MarketDataSocket &) = delete;
        MarketDataSocket &operator=(const MarketDataSocket &) = delete;

        bool connect(const std::string &host, uint16_t port, uint32_t timeout_ms = 5000);

        // Non-blocking receive into pre-allocated buffer
        // Returns number of bytes received, -1 on error, 0 if would block
        // receive atmost max_len bytes
        ssize_t receive(void *buffer, size_t max_len);

        // Non-blocking receive into pre-allocated buffer
        // Returns number of bytes received, -1 on error, 0 if would block
        // receive atmost max_len bytes and atleast n bytes
        // pre: n <= max_len
        // blocks untill n bytes are received
        ssize_t receive_atleast_n(void *buffer, size_t max_len, size_t n);

        bool send_subscription(const std::vector<uint16_t> &symbol_ids);

        bool is_connected() const;
        void disconnect();

        bool set_tcp_nodelay(bool enable);
        bool set_recv_buffer_size(size_t bytes);
        bool set_socket_priority(int priority);
        bool set_non_blocking(bool enable);

        bool reconnect(uint32_t max_retries = 3, uint32_t base_delay_ms = 100);

        int get_fd() const { return socket_fd_; }

        uint64_t get_bytes_received() const { return bytes_received_; }
        uint64_t get_messages_received() const { return messages_received_; }

    private:
        int socket_fd_;
        std::string host_;
        uint16_t port_;

        std::atomic<bool> connected_;
        std::atomic<uint64_t> bytes_received_;
        std::atomic<uint64_t> messages_received_;

        // used in connect()
        bool wait_for_ready(uint32_t timeout_ms);

        uint32_t calculate_backoff_delay(uint32_t attempt, uint32_t base_delay_ms) const;
    };

} // namespace mdfh
