#include "client/feed_handler.h"
#include <iostream>
#include <common/protocol.h>
#include <utility>
#include "client/feed_handler.h"
#include <sys/epoll.h>

namespace mdfh
{

    FeedHandler::FeedHandler(const FeedHandlerConfig &config)
        : config_(config),
          messages_received_(0),
          bytes_received_(0),
          rx_(RECV_BUFFER_SIZE)
    {
        socket_ = std::make_unique<MarketDataSocket>();
    }

    FeedHandler::~FeedHandler()
    {
    }

    bool FeedHandler::connect()
    {
        if (!socket_->connect(config_.host, config_.port))
        {
            return socket_->reconnect(
                config_.reconnect_retries,
                config_.reconnect_base_delay_ms);
        }
        return true;
    }

    bool FeedHandler::subscribe(const std::vector<uint16_t> &symbol_ids)
    {
        return socket_->send_subscription(symbol_ids);
    }

    void FeedHandler::process_data()
    {
        while (true)
        {
            ssize_t n = socket_->receive(
                rx_.write_ptr(),
                rx_.writable_bytes());

            if (n == 0) // EAGAIN or EWOULDBLOCK
            {
                break;
            }
            else if (n > 0)
            {
                rx_.commit_write(n);
                bytes_received_.fetch_add(n, std::memory_order_relaxed);

                while (rx_.readable_bytes() >= sizeof(uint16_t))
                {
                    uint16_t mt =
                        rx_.peek(0) |
                        (rx_.peek(1) << 8);

                    MessageType type =
                        static_cast<MessageType>(mt);

                    size_t msg_size = get_message_size(type);
                    if (msg_size == 0)
                    {
                        std::cerr << "[FeedHandler] Unknown message type\n";
                        rx_.consume(rx_.readable_bytes());
                        return;
                    }

                    if (rx_.readable_bytes() < msg_size)
                        break;

                    if (rx_.contiguous_readable() >= msg_size)
                    {
                        handle_message(
                            type,
                            rx_.read_ptr(),
                            msg_size);
                    }
                    else
                    {
                        alignas(8) uint8_t tmp[MAX_MESSAGE_SIZE];
                        rx_.copy_out(tmp, msg_size);
                        handle_message(type, tmp, msg_size);
                    }

                    rx_.consume(msg_size);
                    messages_received_.fetch_add(1, std::memory_order_relaxed);
                }
            }
            else if (n < 0)
            {
                if (!handle_disconnect())
                {
                    std::cerr << "[FeedHandler] Failed to reconnect after receive error\n";
                    return;
                }
            }
        }
    }

    void FeedHandler::on_epoll_event(uint32_t events)
    {
        if (events & (EPOLLERR | EPOLLHUP))
        {
            if (!handle_disconnect())
            {
                std::cerr << "[FeedHandler] Failed to reconnect after disconnect\n";
            }
            return;
        }

        if (events & EPOLLIN)
        {
            process_data();
            return;
        }
    }

    bool FeedHandler::handle_disconnect()
    {
        std::cerr << "[FeedHandler] Disconnected, attempting reconnect\n";
        return socket_->reconnect(config_.reconnect_retries, config_.reconnect_base_delay_ms);
    }
    void FeedHandler::handle_message(
        MessageType type,
        const uint8_t *data,
        size_t size)
    {
        if (!validate_checksum(data, size))
        {
            std::cerr << "[FeedHandler] Invalid checksum for message type: "
                      << static_cast<uint16_t>(type) << "\n";
            return;
        }

        static uint32_t previous_sequence_number = 0;

        const MessageHeader *header =
            reinterpret_cast<const MessageHeader *>(data);
        if (header->sequence_number != previous_sequence_number + 1)
        {
            std::cerr << "[FeedHandler] Sequence number gap detected. "
                      << "Expected: " << (previous_sequence_number + 1)
                      << " Received: " << header->sequence_number << "\n";
        }
        previous_sequence_number = header->sequence_number;

        switch (type)
        {
        case MessageType::TRADE:
            handle_trade(reinterpret_cast<const TradeMessage *>(data));
            break;

        case MessageType::QUOTE:
            handle_quote(reinterpret_cast<const QuoteMessage *>(data));
            break;
        case MessageType::HEARTBEAT:
            // Heartbeat - no action needed
            break;
        default:
            std::cerr << "[FeedHandler] Unhandled message type:" << static_cast<uint16_t>(type) << std::endl;
            break;
        }
    }
    void FeedHandler::handle_trade(const TradeMessage *msg)
    {
        if (trade_cb_)
            trade_cb_(msg, trade_user_);
    }

    void FeedHandler::handle_quote(const QuoteMessage *msg)
    {
        if (quote_cb_)
            quote_cb_(msg, quote_user_);
    }

} // namespace mdfh
