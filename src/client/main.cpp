#include "client/feed_handler.h"
#include "common/epoll_reactor.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <vector>

using namespace mdfh;

static std::atomic<bool> g_running{true};

void signal_handler(int)
{
    g_running.store(false, std::memory_order_relaxed);
}

struct SymbolView
{
    double bid = 0.0;
    double ask = 0.0;
    uint32_t bid_qty = 0;
    uint32_t ask_qty = 0;
    double last_price = 0.0;
    uint32_t last_qty = 0;
    uint64_t updates = 0;
    uint64_t last_update_ns = 0;
};

int main(int argc, char *argv[])
{
    std::string host = "127.0.0.1";
    uint16_t port = 9876;
    size_t num_symbols = 500;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--host") == 0 && i + 1 < argc)
            host = argv[++i];
        else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc)
            port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--symbols") == 0 && i + 1 < argc)
            num_symbols = static_cast<size_t>(std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--help") == 0)
        {
            std::cout
                << "Usage: " << argv[0] << " [options]\n"
                << "  --host <host>\n"
                << "  --port <port>\n"
                << "  --symbols <num>\n";
            return 0;
        }
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    std::vector<SymbolView> symbols(num_symbols);

    FeedHandlerConfig config;
    config.host = host;
    config.port = port;

    FeedHandler handler(config);

    if (!handler.connect())
    {
        std::cerr << "Connection failed\n";
        return 1;
    }

    handler.set_trade_callback(
        [](const TradeMessage *msg, void *user)
        {
            auto &symbols =
                *static_cast<std::vector<SymbolView> *>(user);

            auto &s = symbols[msg->header.symbol_id];

            s.last_price = msg->payload.price;
            s.last_qty = msg->payload.quantity;
            ++s.updates;

            s.last_update_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch())
                    .count();
        },
        &symbols);

    handler.set_quote_callback(
        [](const QuoteMessage *msg, void *user)
        {
            auto &symbols =
                *static_cast<std::vector<SymbolView> *>(user);

            auto &s = symbols[msg->header.symbol_id];

            s.bid = msg->payload.bid_price;
            s.ask = msg->payload.ask_price;
            s.bid_qty = msg->payload.bid_quantity;
            s.ask_qty = msg->payload.ask_quantity;
            ++s.updates;

            s.last_update_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now().time_since_epoch())
                    .count();
        },
        &symbols);

    EpollReactor reactor;

    constexpr auto feed_handler_cb =
        [](int, uint32_t events, void *user)
    {
        static_cast<FeedHandler *>(user)->on_epoll_event(events);
    };

    reactor.add(
        handler.get_fd(),
        EPOLLIN | EPOLLERR | EPOLLHUP | EPOLLET,
        feed_handler_cb,
        &handler);

    std::vector<uint16_t> symbol_ids(num_symbols);
    for (uint16_t i = 0; i < num_symbols; ++i)
        symbol_ids[i] = i;

    handler.subscribe(symbol_ids);

    uint64_t last_msgs = 0;
    uint64_t last_bytes = 0;
    auto last_ts = std::chrono::steady_clock::now();

    auto enter_alternate_screen = []()
    {
        std::cout << "\033[?1049h";
    };
    auto restore_main_screen = []()
    {
        std::cout << "\033[?1049l";
    };

    auto clear_screen = []()
    {
        std::cout << "\033[H";
    };

    auto render = [&](size_t max_rows)
    {
        clear_screen();

        std::cout
            << "SYMBOL |    BID(Q)     |    ASK(Q)     |   LAST(Q)    | last updated (ns)\n"
            << "--------------------------------------------------------------------------\n";

        std::vector<size_t> order(symbols.size());
        for (size_t i = 0; i < symbols.size(); ++i)
            order[i] = i;

        std::sort(
            order.begin(),
            order.end(),
            [&](size_t a, size_t b)
            {
                return symbols[a].last_update_ns >
                       symbols[b].last_update_ns;
            });

        size_t rows = std::min(max_rows, order.size());
        for (size_t r = 0; r < rows; ++r)
        {
            size_t i = order[r];
            const auto &s = symbols[i];

            if (s.last_update_ns == 0)
                continue;
            auto now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
            std::cout
                << std::setw(6) << i << " | "
                << std::setw(8) << s.bid << "(" << s.bid_qty << ") | "
                << std::setw(8) << s.ask << "(" << s.ask_qty << ") | "
                << std::setw(8) << s.last_price << "(" << s.last_qty << ") | "
                << now - s.last_update_ns << " ns ago \n";
        }
    };

    enter_alternate_screen();

    while (g_running.load(std::memory_order_relaxed))
    {
        reactor.wait(1000);

        auto now = std::chrono::steady_clock::now();
        double dt =
            std::chrono::duration_cast<std::chrono::duration<double>>(now - last_ts).count();

        if (dt >= 1.0)
        {
            uint64_t msgs = handler.get_messages_received();
            uint64_t bytes = handler.get_bytes_received();

            render(20);

            std::cout
                << "\n[Rate] msgs/s=" << (msgs - last_msgs) / dt
                << " bytes/s=" << (bytes - last_bytes) / dt
                << " total_msgs=" << msgs
                << " connected=" << handler.is_connected()
                << "\n";

            last_msgs = msgs;
            last_bytes = bytes;
            last_ts = now;
        }
    }

    reactor.remove(handler.get_fd());
    restore_main_screen();
    return 0;
}
