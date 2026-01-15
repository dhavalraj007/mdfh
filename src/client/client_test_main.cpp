#include "client/socket.h"
#include <iostream>
#include <vector>
#include <chrono>
#include <thread>
#include <cstring>
#include <atomic>
#include <csignal>

using namespace mdfh;
using clock_ns = std::chrono::steady_clock;

static constexpr uint64_t TARGET_MESSAGES = 1'000'000;
static constexpr size_t MESSAGE_SIZE = 44;
static constexpr int MAX_DISCONNECTS = 3;

static std::atomic<bool> g_simulate_disconnect{false};
static std::atomic<bool> g_terminate{false};

static void sigint_handler(int)
{
    static int count = 0;
    ++count;

    if (count <= MAX_DISCONNECTS)
        g_simulate_disconnect.store(true, std::memory_order_relaxed);
    else
        g_terminate.store(true, std::memory_order_relaxed);
}

int main()
{
    std::signal(SIGINT, sigint_handler);

    const std::string host = "127.0.0.1";
    const uint16_t port = 9876;

    MarketDataSocket socket;

    std::vector<uint16_t> symbol_ids(500);
    for (uint16_t i = 0; i < 500; ++i)
        symbol_ids[i] = i;

    uint64_t messages_received = 0;
    uint64_t last_rate_count = 0;
    int disconnects_seen = 0;

    auto start_time = clock_ns::now();
    auto last_rate_time = start_time;

    alignas(64) uint8_t buffer[4096];
    size_t buffered = 0;

reconnect:
    if (!socket.connect(host, port))
    {
        std::cerr << "Connect failed\n";
        return 1;
    }

    socket.set_tcp_nodelay(true);
    socket.send_subscription(symbol_ids);

    std::cout << "Connected & subscribed (500 symbols)\n";

    while (!g_terminate.load(std::memory_order_relaxed) &&
           messages_received < TARGET_MESSAGES)
    {
        if (g_simulate_disconnect.load(std::memory_order_relaxed))
        {
            g_simulate_disconnect.store(false, std::memory_order_relaxed);

            ++disconnects_seen;
            socket.disconnect();

            std::cerr << "Simulated disconnect ("
                      << disconnects_seen << ")\n";

            if (disconnects_seen > MAX_DISCONNECTS)
                break;

            socket.reconnect();
            goto reconnect;
        }

        ssize_t n = socket.receive(buffer + buffered,
                                   sizeof(buffer) - buffered);

        if (n > 0)
        {
            buffered += static_cast<size_t>(n);

            while (buffered >= MESSAGE_SIZE)
            {
                buffered -= MESSAGE_SIZE;
                ++messages_received;

                if (buffered > 0)
                {
                    std::memmove(buffer,
                                 buffer + MESSAGE_SIZE,
                                 buffered);
                }
            }
        }
        else if (n == 0)
        {
            std::this_thread::sleep_for(
                std::chrono::microseconds(50));
        }
        else
        {
            ++disconnects_seen;
            socket.disconnect();

            std::cerr << "Disconnected ("
                      << disconnects_seen << ")\n";

            if (disconnects_seen > MAX_DISCONNECTS)
                break;

            socket.reconnect();
            goto reconnect;
        }

        auto now = clock_ns::now();
        if (now - last_rate_time >= std::chrono::seconds(1))
        {
            uint64_t msgs_in_interval =
                messages_received - last_rate_count;

            double rate =
                static_cast<double>(msgs_in_interval);

            std::cout << "Rate: " << rate
                      << " msgs/sec, total="
                      << messages_received << "\n";

            last_rate_count = messages_received;
            last_rate_time = now;
        }
    }

    socket.disconnect();

    auto end_time = clock_ns::now();
    double total_seconds =
        std::chrono::duration<double>(end_time - start_time).count();

    double avg_rate =
        total_seconds > 0
            ? static_cast<double>(messages_received) / total_seconds
            : 0.0;

    std::cout << "\n=== Summary ===\n";
    std::cout << "Messages received : "
              << messages_received << "\n";
    std::cout << "Disconnects       : "
              << disconnects_seen << "\n";
    std::cout << "Total time (s)    : "
              << total_seconds << "\n";
    std::cout << "Average rate      : "
              << avg_rate << " msgs/sec\n";

    return 0;
}
