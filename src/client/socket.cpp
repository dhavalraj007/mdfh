
#include "client/socket.h"
#include "common/protocol.h"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include <thread>
#include <chrono>

namespace mdfh
{

    MarketDataSocket::MarketDataSocket()
        : socket_fd_(-1),
          port_(0),
          connected_(false),
          bytes_received_(0) {}

    MarketDataSocket::~MarketDataSocket()
    {
        disconnect();
    }

    bool MarketDataSocket::connect(const std::string &host, uint16_t port, uint32_t timeout_ms)
    {
        if (connected_.load())
            disconnect();

        host_ = host;
        port_ = port;

        socket_fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (socket_fd_ < 0)
        {
            std::cerr << "[Socket] Failed to create socket: " << strerror(errno) << "\n";
            return false;
        }

        if (!set_non_blocking(true))
        {
            close(socket_fd_);
            socket_fd_ = -1;
            return false;
        }

        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);

        if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0)
        {
            struct hostent *he = gethostbyname(host.c_str());
            if (!he)
            {
                std::cerr << "[Socket] Failed to resolve host: " << host << "\n";
                close(socket_fd_);
                socket_fd_ = -1;
                return false;
            }
            memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
        }

        int ret = ::connect(socket_fd_, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));
        if (ret < 0)
        {
            if (errno != EINPROGRESS)
            {
                std::cerr << "[Socket] Connect failed: " << strerror(errno) << "\n";
                close(socket_fd_);
                socket_fd_ = -1;
                return false;
            }

            if (!wait_for_ready(timeout_ms))
            {
                std::cerr << "[Socket] Connect timeout\n";
                close(socket_fd_);
                socket_fd_ = -1;
                return false;
            }

            int error = 0;
            socklen_t len = sizeof(error);
            if (getsockopt(socket_fd_, SOL_SOCKET, SO_ERROR, &error, &len) < 0 || error != 0)
            {
                std::cerr << "[Socket] Connect failed: " << strerror(error) << "\n";
                close(socket_fd_);
                socket_fd_ = -1;
                return false;
            }
        }

        set_tcp_nodelay(true);

        connected_.store(true);
        std::cout << "[Socket] Connected to " << host << ":" << port << "\n";
        return true;
    }

    ssize_t MarketDataSocket::receive(void *buffer, size_t max_len)
    {
        if (!connected_.load() || socket_fd_ < 0)
            return -1;

        ssize_t n = recv(socket_fd_, buffer, max_len, MSG_DONTWAIT);

        if (n > 0)
        {
            bytes_received_.fetch_add(n, std::memory_order_relaxed);
            return n;
        }

        if (n == 0)
        {
            connected_.store(false);
            return -1;
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return 0;

        // n < 0
        connected_.store(false);
        return -1;
    }

    // 10,2
    ssize_t mdfh::MarketDataSocket::receive_atleast_n(void *buffer, size_t max_len, size_t n)
    {
        ssize_t total_received = 0;
        while (total_received < n)
        {
            ssize_t received = receive(static_cast<uint8_t *>(buffer) + total_received, max_len - total_received);
            if (received < 0)
            {
                return -1; // Error or disconnected
            }
            // if received == 0, it means would block, so we continue trying until we get n bytes
            total_received += received;
        }
        return total_received;
    }

    bool MarketDataSocket::send_subscription(const std::vector<uint16_t> &symbol_ids)
    {
        if (!connected_.load() || socket_fd_ < 0)
            return false;

        // Format: [command:1][count:2][symbol_ids:2*count]
        size_t msg_size = 3 + symbol_ids.size() * sizeof(uint16_t);
        std::vector<uint8_t> buf(msg_size);

        buf[0] = 0xFF;
        uint16_t count = static_cast<uint16_t>(symbol_ids.size());
        memcpy(&buf[1], &count, sizeof(count));
        memcpy(&buf[3], symbol_ids.data(), symbol_ids.size() * sizeof(uint16_t));

        ssize_t sent = send(socket_fd_, buf.data(), msg_size, MSG_NOSIGNAL);
        if (sent != static_cast<ssize_t>(msg_size))
        {
            std::cerr << "[Socket] Failed to send subscription\n";
            return false;
        }

        std::cout << "[Socket] Subscribed to " << symbol_ids.size() << " symbols\n";
        return true;
    }

    bool MarketDataSocket::is_connected() const
    {
        return connected_.load();
    }

    void MarketDataSocket::disconnect()
    {
        connected_.store(false);

        if (socket_fd_ >= 0)
        {
            close(socket_fd_);
            socket_fd_ = -1;
        }
    }

    bool MarketDataSocket::set_tcp_nodelay(bool enable)
    {
        if (socket_fd_ < 0)
            return false;

        int flag = enable ? 1 : 0;
        if (setsockopt(socket_fd_, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag)) < 0)
        {
            std::cerr << "[Socket] Failed to set TCP_NODELAY: " << strerror(errno) << "\n";
            return false;
        }
        return true;
    }

    bool MarketDataSocket::set_recv_buffer_size(size_t bytes)
    {
        if (socket_fd_ < 0)
            return false;

        int size = static_cast<int>(bytes);
        if (setsockopt(socket_fd_, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) < 0)
        {
            std::cerr << "[Socket] Failed to set SO_RCVBUF: " << strerror(errno) << "\n";
            return false;
        }
        return true;
    }

    bool MarketDataSocket::set_socket_priority(int priority)
    {
        if (socket_fd_ < 0)
            return false;

        if (setsockopt(socket_fd_, SOL_SOCKET, SO_PRIORITY, &priority, sizeof(priority)) < 0)
        {
            std::cerr << "[Socket] Failed to set SO_PRIORITY: " << strerror(errno) << "\n";
            return false;
        }
        return true;
    }

    bool MarketDataSocket::set_non_blocking(bool enable)
    {
        if (socket_fd_ < 0)
            return false;

        int flags = fcntl(socket_fd_, F_GETFL, 0);
        if (flags < 0)
        {
            std::cerr << "[Socket] Failed to get flags: " << strerror(errno) << "\n";
            return false;
        }

        if (enable)
            flags |= O_NONBLOCK;
        else
            flags &= ~O_NONBLOCK;

        if (fcntl(socket_fd_, F_SETFL, flags) < 0)
        {
            std::cerr << "[Socket] Failed to set non-blocking: " << strerror(errno) << "\n";
            return false;
        }
        return true;
    }

    bool MarketDataSocket::reconnect(uint32_t max_retries, uint32_t base_delay_ms)
    {
        disconnect();

        for (uint32_t attempt = 0; attempt < max_retries; ++attempt)
        {
            if (attempt > 0)
            {
                uint32_t delay = calculate_backoff_delay(attempt - 1, base_delay_ms);
                std::cout << "[Socket] Reconnect attempt " << (attempt + 1) << "/" << max_retries
                          << " in " << delay << "ms\n";
                std::this_thread::sleep_for(std::chrono::milliseconds(delay));
            }

            if (connect(host_, port_))
                return true;
        }

        std::cerr << "[Socket] Reconnection failed after " << max_retries << " attempts\n";
        return false;
    }

    bool MarketDataSocket::wait_for_ready(uint32_t timeout_ms)
    {
        fd_set writefds;
        FD_ZERO(&writefds);
        FD_SET(socket_fd_, &writefds);

        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;

        int ret = select(socket_fd_ + 1, nullptr, &writefds, nullptr, &tv);
        return ret > 0;
    }

    uint32_t MarketDataSocket::calculate_backoff_delay(uint32_t attempt, uint32_t base_delay_ms) const
    {
        uint32_t delay = base_delay_ms * (1 << attempt);
        return std::min(delay, 10000u);
    }

} // namespace mdfh