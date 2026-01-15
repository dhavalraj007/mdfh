#include "server/exchange_simulator.h"
#include <iostream>
#include <csignal>
#include <atomic>
#include <cstring>
#include <thread>

std::atomic<bool> g_shutdown_requested(false);
mdfh::ExchangeSimulator *g_simulator = nullptr;

void signal_handler(int signal)
{
    if (signal == SIGINT || signal == SIGTERM)
    {
        std::cout << "\nShutdown requested...\n";
        g_shutdown_requested.store(true);

        if (g_simulator)
        {
            g_simulator->stop();
        }
    }
}

int main(int argc, char *argv[])
{
    uint16_t port = 9876;
    size_t num_symbols = 100;
    uint32_t tick_rate = 100'000;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc)
        {
            port = static_cast<uint16_t>(std::atoi(argv[++i]));
        }
        else if (std::strcmp(argv[i], "--symbols") == 0 && i + 1 < argc)
        {
            num_symbols = static_cast<size_t>(std::atoi(argv[++i]));
        }
        else if (std::strcmp(argv[i], "--tick-rate") == 0 && i + 1 < argc)
        {
            tick_rate = static_cast<uint32_t>(std::atoi(argv[++i]));
        }
        else if (std::strcmp(argv[i], "--help") == 0)
        {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  --port <port>       Server port (default: 9876)\n"
                      << "  --symbols <num>     Number of symbols (default: 100)\n"
                      << "  --tick-rate <rate>  Ticks per second (default: 10000)\n"
                      << "  --help              Show this help\n";
            return 0;
        }
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    std::cout << "=== NSE Exchange Simulator ===\n";
    std::cout << "Port: " << port << "\n";
    std::cout << "Symbols: " << num_symbols << "\n";
    std::cout << "Tick Rate: " << tick_rate << " msgs/sec\n";
    std::cout << "==============================\n\n";

    try
    {
        mdfh::ExchangeSimulator simulator(port, num_symbols);
        simulator.set_tick_rate(tick_rate);

        g_simulator = &simulator;

        if (!simulator.start())
        {
            std::cerr << "Failed to start exchange simulator\n";
            return 1;
        }

        std::cout << "Exchange simulator started. Waiting for connections...\n";
        std::cout << "Press Ctrl+C to stop.\n\n";

        simulator.run();
    }
    catch (const std::exception &e)
    {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    std::cout << "Exchange simulator stopped.\n";
    return 0;
}
