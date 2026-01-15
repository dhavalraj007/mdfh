#include "server/exchange_simulator.h"
#include "server/tick_generator.h"
#include "server/client_manager.h"
#include "common/protocol.h"
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include <chrono>
#include <thread>

namespace mdfh
{

    ExchangeSimulator::ExchangeSimulator(uint16_t port, size_t num_symbols)
        : port_(port),
          num_symbols_(num_symbols),
          server_fd_(-1),
          epoll_fd_(-1),
          running_(false),
          ticks_per_second_(10000),
          fault_injection_enabled_(false),
          fault_injection_rate_(0.0),
          total_ticks_generated_(0),
          total_messages_sent_(0)
    {
        tick_generator_ = std::make_unique<TickGenerator>(num_symbols);
        client_manager_ = std::make_unique<ClientManager>();
    }

    ExchangeSimulator::~ExchangeSimulator()
    {
        stop();
        if (epoll_fd_ >= 0)
            close(epoll_fd_);
        if (server_fd_ >= 0)
            close(server_fd_);
    }

    bool ExchangeSimulator::start()
    {
        if (!setup_server_socket())
            return false;

        if (!setup_epoll())
            return false;

        running_.store(true, std::memory_order_relaxed);
        return true;
    }

    void ExchangeSimulator::run()
    {
        std::cout << "[Simulator] Event loop started\n";

        constexpr int MAX_EVENTS = 64;
        struct epoll_event events[MAX_EVENTS];

        auto last_tick_time = std::chrono::steady_clock::now();
        auto last_heartbeat_time = last_tick_time;
        auto last_stats_time = last_tick_time;

        constexpr auto HEARTBEAT_INTERVAL = std::chrono::seconds(1);
        constexpr auto STATS_INTERVAL = std::chrono::seconds(1);

        while (running_.load(std::memory_order_relaxed))
        {
            auto now = std::chrono::steady_clock::now();

            uint32_t tick_rate = ticks_per_second_.load(std::memory_order_relaxed);
            auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(now - last_tick_time).count();

            size_t client_count = client_manager_->get_client_count();
            if (client_count > 0 && elapsed_us > 0)
            {
                int64_t ticks_to_generate = (elapsed_us * tick_rate) / 1000000;

                for (int64_t i = 0; i < ticks_to_generate; ++i)
                {
                    generate_and_broadcast();
                }

                if (ticks_to_generate > 0)
                {
                    last_tick_time = now;
                }
            }
            else
            {
                last_tick_time = now;
            }

            if (now - last_heartbeat_time >= HEARTBEAT_INTERVAL && client_count > 0)
            {
                size_t hb_size = 0;
                auto heartbeat = tick_generator_->generate_heartbeat(hb_size);
                if (heartbeat && hb_size > 0)
                {
                    client_manager_->broadcast_message(heartbeat.get(), hb_size);
                }
                last_heartbeat_time = now;
            }

            if (now - last_stats_time >= STATS_INTERVAL)
            {
                double dt =
                    std::chrono::duration_cast<std::chrono::duration<double>>(now - last_stats_time).count();

                static uint64_t last_msgs = 0;
                uint64_t ticks = total_ticks_generated_.load();
                uint64_t msgs = total_messages_sent_.load();
                std::cout << "[Simulator] Stats: " << ticks << " ticks generated, "
                          << msgs << " messages sent, "
                          << client_count << " clients connected"
                          << " | Tick Rate: " << ((ticks - last_msgs) / dt) << " ticks/sec\n";
                last_msgs = msgs;
                last_stats_time = now;
            }

            int nfds = epoll_wait(epoll_fd_, events, MAX_EVENTS, 1);

            if (nfds < 0)
            {
                if (errno == EINTR)
                    continue;
                std::cerr << "[Simulator] epoll_wait error: " << strerror(errno) << "\n";
                break;
            }

            for (int i = 0; i < nfds; ++i)
            {
                int fd = events[i].data.fd;

                if (fd == server_fd_)
                {
                    handle_new_connection();
                }
                else
                {
                    if (events[i].events & (EPOLLRDHUP | EPOLLERR | EPOLLHUP))
                    {
                        handle_client_disconnect_event(fd);
                    }
                    else if (events[i].events & EPOLLIN)
                    {
                        handle_client_data(fd);
                    }
                }
            }
        }

        std::cout << "[Simulator] Event loop stopped\n";
    }

    void ExchangeSimulator::stop()
    {
        running_.store(false, std::memory_order_relaxed);
    }

    void ExchangeSimulator::set_tick_rate(uint32_t ticks_per_second)
    {
        ticks_per_second_.store(ticks_per_second, std::memory_order_relaxed);
    }

    void ExchangeSimulator::enable_fault_injection(bool enable)
    {
        fault_injection_enabled_.store(enable, std::memory_order_relaxed);
    }

    void ExchangeSimulator::set_fault_injection_rate(double rate)
    {
        fault_injection_rate_.store(rate, std::memory_order_relaxed);
    }

    uint64_t ExchangeSimulator::get_total_ticks_generated() const
    {
        return total_ticks_generated_.load(std::memory_order_relaxed);
    }

    uint64_t ExchangeSimulator::get_total_messages_sent() const
    {
        return total_messages_sent_.load(std::memory_order_relaxed);
    }

    size_t ExchangeSimulator::get_connected_clients() const
    {
        return client_manager_->get_client_count();
    }

    bool ExchangeSimulator::setup_server_socket()
    {
        server_fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd_ < 0)
        {
            std::cerr << "[Simulator] Failed to create socket: " << strerror(errno) << "\n";
            return false;
        }

        int opt = 1;

        if (setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0)
        {
            std::cerr << "[Simulator] Failed to set SO_REUSEADDR: " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        if (setsockopt(server_fd_, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) < 0)
        {
            std::cerr << "[Simulator] Failed to set SO_REUSEPORT: " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        if (setsockopt(server_fd_, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt)) < 0)
        {
            std::cerr << "[Simulator] Failed to set TCP_NODELAY: " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        int flags = fcntl(server_fd_, F_GETFL, 0);
        if (flags < 0 || fcntl(server_fd_, F_SETFL, flags | O_NONBLOCK) < 0)
        {
            std::cerr << "[Simulator] Failed to set non-blocking: " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(port_);

        if (bind(server_fd_, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) < 0)
        {
            std::cerr << "[Simulator] Failed to bind to port " << port_ << ": " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        if (listen(server_fd_, SOMAXCONN) < 0)
        {
            std::cerr << "[Simulator] Failed to listen: " << strerror(errno) << "\n";
            close(server_fd_);
            return false;
        }

        std::cout << "[Simulator] Server socket listening on port " << port_ << "\n";
        return true;
    }

    bool ExchangeSimulator::setup_epoll()
    {
        epoll_fd_ = epoll_create1(0);
        if (epoll_fd_ < 0)
        {
            std::cerr << "[Simulator] Failed to create epoll: " << strerror(errno) << "\n";
            return false;
        }

        struct epoll_event ev{};
        ev.events = EPOLLIN | EPOLLET;
        ev.data.fd = server_fd_;

        if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, server_fd_, &ev) < 0)
        {
            std::cerr << "[Simulator] Failed to add server socket to epoll: " << strerror(errno) << "\n";
            close(epoll_fd_);
            return false;
        }

        std::cout << "[Simulator] epoll instance created (edge-triggered mode)\n";
        return true;
    }

    void ExchangeSimulator::handle_new_connection()
    {
        while (true)
        {
            struct sockaddr_in client_addr{};
            socklen_t addr_len = sizeof(client_addr);

            int client_fd = accept(server_fd_,
                                   reinterpret_cast<struct sockaddr *>(&client_addr),
                                   &addr_len);

            if (client_fd < 0)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    break;
                std::cerr << "[Simulator] accept() error: " << strerror(errno) << "\n";
                break;
            }

            int flags = fcntl(client_fd, F_GETFL, 0);
            if (flags >= 0)
            {
                fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);
            }

            int opt = 1;
            setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));

            struct epoll_event ev{};
            ev.events = EPOLLIN | EPOLLET | EPOLLRDHUP;
            ev.data.fd = client_fd;

            if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, client_fd, &ev) < 0)
            {
                std::cerr << "[Simulator] Failed to add client to epoll: " << strerror(errno) << "\n";
                close(client_fd);
                continue;
            }

            client_manager_->add_client(client_fd);

            char ip_str[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));
            std::cout << "[Simulator] New client connected: " << ip_str
                      << ":" << ntohs(client_addr.sin_port)
                      << " (fd=" << client_fd << ", total=" << client_manager_->get_client_count() << ")\n";
        }
    }

    void ExchangeSimulator::handle_client_disconnect_event(int client_fd)
    {
        epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, client_fd, nullptr);
        client_manager_->remove_client(client_fd);

        std::cout << "[Simulator] Client disconnected (fd=" << client_fd
                  << ", remaining=" << client_manager_->get_client_count() << ")\n";
    }

    void ExchangeSimulator::handle_client_data(int client_fd)
    {
        uint8_t buf[1024];
        ssize_t total_read = 0;

        while (true)
        {
            ssize_t n = recv(client_fd, buf + total_read, sizeof(buf) - total_read, 0);
            if (n <= 0)
            {
                if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                    break;
                return;
            }
            total_read += n;

            if (total_read >= static_cast<ssize_t>(sizeof(buf)))
                break;
        }

        if (total_read < 3)
            return;

        // Subscription message format: [command:1][count:2][symbol_ids:2*count]
        const uint8_t *ptr = buf;
        uint8_t command = ptr[0];

        if (command != 0xFF)
            return;

        uint16_t count;
        std::memcpy(&count, ptr + 1, sizeof(count));

        size_t expected_size = 3 + count * sizeof(uint16_t);
        if (static_cast<size_t>(total_read) < expected_size)
            return;

        const uint16_t *symbol_ids = reinterpret_cast<const uint16_t *>(ptr + 3);

        if (client_manager_->handle_subscription(client_fd, symbol_ids, count))
        {
            std::cout << "[Simulator] Client fd=" << client_fd
                      << " subscribed to " << count << " symbols\n";
        }
    }

    void ExchangeSimulator::generate_and_broadcast()
    {
        size_t message_size = 0;
        auto message = tick_generator_->generate_random_tick(message_size);

        if (!message || message_size == 0)
            return;

        const MessageHeader *header = reinterpret_cast<const MessageHeader *>(message.get());
        uint16_t symbol_id = header->symbol_id;

        size_t sent_count = client_manager_->broadcast_to_symbol(symbol_id, message.get(), message_size);

        total_ticks_generated_.fetch_add(1, std::memory_order_relaxed);
        total_messages_sent_.fetch_add(sent_count, std::memory_order_relaxed);
    }

} // namespace mdfh
