#pragma once

#include <cstdint>
#include <cstring>
#include <chrono>

namespace mdfh
{

    // Message types
    enum class MessageType : uint16_t
    {
        TRADE = 0x01,
        QUOTE = 0x02,
        HEARTBEAT = 0x03,
        SUBSCRIBE = 0xFF // Client -> Server subscription request
    };

    // Message header (16 bytes)
    struct alignas(8) MessageHeader
    {
        uint16_t message_type;    // MessageType enum
        uint16_t symbol_id;       // 0-499 for symbols
        uint32_t sequence_number; // Monotonically increasing
        uint64_t timestamp;       // Nanoseconds since epoch

        MessageHeader() : message_type(0), symbol_id(0), sequence_number(0), timestamp(0) {}
    } __attribute__((packed));

    static_assert(sizeof(MessageHeader) == 16, "MessageHeader must be 16 bytes");

    // Trade payload (12 bytes)
    struct TradePayload
    {
        double price;      // Last traded price (8 bytes)
        uint32_t quantity; // Trade quantity (4 bytes)

        TradePayload() : price(0.0), quantity(0) {}
    } __attribute__((packed));

    static_assert(sizeof(TradePayload) == 12, "TradePayload must be 12 bytes");

    // Quote payload (24 bytes)
    struct QuotePayload
    {
        double bid_price;      // Best bid price (8 bytes)
        uint32_t bid_quantity; // Bid quantity (4 bytes)
        double ask_price;      // Best ask price (8 bytes)
        uint32_t ask_quantity; // Ask quantity (4 bytes)

        QuotePayload() : bid_price(0.0), bid_quantity(0), ask_price(0.0), ask_quantity(0) {}
    } __attribute__((packed));

    static_assert(sizeof(QuotePayload) == 24, "QuotePayload must be 24 bytes");

    // Complete message structures
    struct TradeMessage
    {
        MessageHeader header;
        TradePayload payload;
        uint32_t checksum; // XOR of all previous bytes

        TradeMessage() : checksum(0)
        {
            header.message_type = static_cast<uint16_t>(MessageType::TRADE);
        }
    } __attribute__((packed));

    struct QuoteMessage
    {
        MessageHeader header;
        QuotePayload payload;
        uint32_t checksum; // XOR of all previous bytes

        QuoteMessage() : checksum(0)
        {
            header.message_type = static_cast<uint16_t>(MessageType::QUOTE);
        }
    } __attribute__((packed));

    struct HeartbeatMessage
    {
        MessageHeader header;
        uint32_t checksum; // XOR of all previous bytes

        HeartbeatMessage() : checksum(0)
        {
            header.message_type = static_cast<uint16_t>(MessageType::HEARTBEAT);
        }
    } __attribute__((packed));

    // Subscription message (Client -> Server)
    struct SubscriptionMessage
    {
        uint8_t command; // 0xFF = Subscribe
        uint16_t count;  // Number of symbols
        // Followed by array of uint16_t symbol_ids

        SubscriptionMessage() : command(0xFF), count(0) {}
    } __attribute__((packed));

    // Message size constants
    constexpr size_t TRADE_MESSAGE_SIZE = sizeof(TradeMessage);
    constexpr size_t QUOTE_MESSAGE_SIZE = sizeof(QuoteMessage);
    constexpr size_t HEARTBEAT_MESSAGE_SIZE = sizeof(HeartbeatMessage);
    constexpr size_t MAX_MESSAGE_SIZE = QUOTE_MESSAGE_SIZE;
    constexpr size_t MIN_MESSAGE_SIZE = HEARTBEAT_MESSAGE_SIZE;

    // Helper functions
    inline uint32_t calculate_checksum(const void *data, size_t len)
    {
        uint32_t checksum = 0;
        const uint8_t *bytes = static_cast<const uint8_t *>(data);
        for (size_t i = 0; i < len; ++i)
        {
            checksum ^= bytes[i];
        }
        return checksum;
    }

    inline bool validate_checksum(const void *message, size_t message_size)
    {
        if (message_size < sizeof(MessageHeader) + sizeof(uint32_t))
        {
            return false;
        }

        const uint8_t *msg_bytes = static_cast<const uint8_t *>(message);
        const uint32_t *stored_checksum =
            reinterpret_cast<const uint32_t *>(msg_bytes + message_size - sizeof(uint32_t));

        uint32_t calculated = calculate_checksum(msg_bytes, message_size - sizeof(uint32_t));
        return calculated == *stored_checksum;
    }

    inline void set_checksum(void *message, size_t message_size)
    {
        if (message_size < sizeof(MessageHeader) + sizeof(uint32_t))
        {
            return;
        }

        uint8_t *msg_bytes = static_cast<uint8_t *>(message);
        uint32_t *checksum_field =
            reinterpret_cast<uint32_t *>(msg_bytes + message_size - sizeof(uint32_t));

        *checksum_field = calculate_checksum(msg_bytes, message_size - sizeof(uint32_t));
    }

    // Get message size from message type
    inline size_t get_message_size(MessageType type)
    {
        switch (type)
        {
        case MessageType::TRADE:
            return TRADE_MESSAGE_SIZE;
        case MessageType::QUOTE:
            return QUOTE_MESSAGE_SIZE;
        case MessageType::HEARTBEAT:
            return HEARTBEAT_MESSAGE_SIZE;
        default:
            return 0;
        }
    }

    // TODO: should be in helpers file. Utility function
    inline uint64_t get_timestamp_ns()
    {
        auto now = std::chrono::steady_clock::now();
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
                   now.time_since_epoch())
            .count();
    }
} // namespace mdfh
