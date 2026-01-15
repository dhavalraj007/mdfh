#pragma once

#include <cstdint>
#include <vector>
#include <memory>
#include <atomic>
#include <thread>

namespace mdfh
{

class TickGenerator;
class ClientManager;

class ExchangeSimulator
{
public:
    ExchangeSimulator(uint16_t port, size_t num_symbols = 100);
    ~ExchangeSimulator();

    ExchangeSimulator(const ExchangeSimulator &) = delete;
    ExchangeSimulator &operator=(const ExchangeSimulator &) = delete;

    bool start();
    void run();
    void stop();

    void set_tick_rate(uint32_t ticks_per_second);
    void enable_fault_injection(bool enable);
    void set_fault_injection_rate(double rate);

    uint64_t get_total_ticks_generated() const;
    uint64_t get_total_messages_sent() const;
    size_t get_connected_clients() const;

private:
    uint16_t port_;
    size_t num_symbols_;
    int server_fd_;
    int epoll_fd_;

    std::atomic<bool> running_;
    std::atomic<uint32_t> ticks_per_second_;
    std::atomic<bool> fault_injection_enabled_;
    std::atomic<double> fault_injection_rate_;

    std::unique_ptr<TickGenerator> tick_generator_;
    std::unique_ptr<ClientManager> client_manager_;

    std::atomic<uint64_t> total_ticks_generated_;
    std::atomic<uint64_t> total_messages_sent_;

    bool setup_server_socket();
    bool setup_epoll();

    void handle_new_connection();
    void handle_client_disconnect_event(int client_fd);
    void handle_client_data(int client_fd);
    void generate_and_broadcast();
};

} // namespace mdfh
