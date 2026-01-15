#pragma once
#include "client/socket.h"
#include <memory>
#include <atomic>
#include <string>
#include <vector>
#include <common/byte_ring_buffer.h>
#include <common/protocol.h>

namespace mdfh
{
    struct FeedHandlerConfig
    {
        std::string host;
        uint16_t port;
        uint32_t reconnect_retries;
        uint32_t reconnect_base_delay_ms;

        FeedHandlerConfig()
            : host("localhost"),
              port(9876),
              reconnect_retries(3),
              reconnect_base_delay_ms(100) {}
    };

    class FeedHandler
    {
    public:
        using TradeCallback = void (*)(const TradeMessage *msg, void *user);
        using QuoteCallback = void (*)(const QuoteMessage *msg, void *user);

        explicit FeedHandler(const FeedHandlerConfig &config);
        ~FeedHandler();

        FeedHandler(const FeedHandler &) = delete;
        FeedHandler &operator=(const FeedHandler &) = delete;

        bool connect();
        bool subscribe(const std::vector<uint16_t> &symbol_ids);

        void set_trade_callback(TradeCallback cb, void *user)
        {
            trade_cb_ = cb;
            trade_user_ = user;
        }

        void set_quote_callback(QuoteCallback cb, void *user)
        {
            quote_cb_ = cb;
            quote_user_ = user;
        }

        uint64_t get_messages_received() const
        {
            return messages_received_.load(std::memory_order_relaxed);
        }

        uint64_t get_bytes_received() const
        {
            return bytes_received_.load(std::memory_order_relaxed);
        }

        bool is_connected() const
        {
            return socket_ && socket_->is_connected();
        }

        int get_fd() const
        {
            return socket_ ? socket_->get_fd() : -1;
        }

        void on_epoll_event(uint32_t events);

        void handle_trade(const TradeMessage *msg);
        void handle_quote(const QuoteMessage *msg);
        void handle_message(MessageType type, const uint8_t *data, size_t size);
        void process_data();

    private:
        bool handle_disconnect();

        FeedHandlerConfig config_;

        std::unique_ptr<MarketDataSocket> socket_;

        std::atomic<uint64_t> messages_received_;
        std::atomic<uint64_t> bytes_received_;

        static constexpr size_t RECV_BUFFER_SIZE = 1024 * 1024;
        ByteRingBuffer rx_{RECV_BUFFER_SIZE};

        TradeCallback trade_cb_ = nullptr;
        void *trade_user_ = nullptr;
        QuoteCallback quote_cb_ = nullptr;
        void *quote_user_ = nullptr;
    };

} // namespace mdfh