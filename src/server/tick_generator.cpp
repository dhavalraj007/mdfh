#include "server/tick_generator.h"
#include <cmath>
#include <random>
#include <cstring>

namespace mdfh
{

    TickGenerator::TickGenerator(size_t num_symbols)
        : sequence_number_(1),
          rng_(std::random_device{}()),
          normal_dist_(0.0, 1.0),
          uniform_dist_(0.0, 1.0)
    {
        symbols_.resize(num_symbols);
        for (size_t i = 0; i < num_symbols; ++i)
        {
            initialize_symbol(symbols_[i], static_cast<uint16_t>(i));
        }
    }

    std::unique_ptr<uint8_t[]> TickGenerator::generate_tick(uint16_t symbol_id, size_t &message_size)
    {
        if (symbol_id >= symbols_.size())
        {
            message_size = 0;
            return nullptr;
        }

        update_price_gbm(symbols_[symbol_id]);

        if (uniform_dist_(rng_) < 0.3)
        {
            return generate_trade_message(symbols_[symbol_id], message_size);
        }
        else
        {
            return generate_quote_message(symbols_[symbol_id], message_size);
        }
    }

    std::unique_ptr<uint8_t[]> TickGenerator::generate_random_tick(size_t &message_size)
    {
        uint16_t symbol_id = static_cast<uint16_t>(uniform_dist_(rng_) * symbols_.size());
        return generate_tick(symbol_id, message_size);
    }

    std::unique_ptr<uint8_t[]> TickGenerator::generate_heartbeat(size_t &message_size)
    {
        message_size = sizeof(HeartbeatMessage);
        auto buffer = std::make_unique<uint8_t[]>(message_size);

        HeartbeatMessage *msg = reinterpret_cast<HeartbeatMessage *>(buffer.get());
        msg->header.message_type = static_cast<uint16_t>(MessageType::HEARTBEAT);
        msg->header.symbol_id = 0;
        msg->header.sequence_number = sequence_number_++;
        msg->header.timestamp = get_timestamp_ns();

        set_checksum(msg, message_size);

        return buffer;
    }

    const SymbolState &TickGenerator::get_symbol_state(uint16_t symbol_id) const
    {
        static SymbolState dummy;
        if (symbol_id >= symbols_.size())
            return dummy;
        return symbols_[symbol_id];
    }

    void TickGenerator::initialize_symbol(SymbolState &symbol, uint16_t id)
    {
        symbol.symbol_id = id;
        symbol.current_price = 100.0 + uniform_dist_(rng_) * 4900.0;
        symbol.volatility = 0.01 + uniform_dist_(rng_) * 0.05;
        symbol.drift = 0.0;
        symbol.bid_ask_spread = 0.0005 + uniform_dist_(rng_) * 0.0015;
        symbol.volume = 0;
        symbol.last_timestamp = get_timestamp_ns();
    }

    void TickGenerator::update_price_gbm(SymbolState &symbol)
    {
        // GBM: dS = μ*S*dt + σ*S*dW
        double dW = generate_normal();
        double drift_term = symbol.drift * symbol.current_price * dt_;
        double volatility_term = symbol.volatility * symbol.current_price * std::sqrt(dt_) * dW;

        symbol.current_price += drift_term + volatility_term;

        if (symbol.current_price < 0.01)
        {
            symbol.current_price = 0.01;
        }
    }

    double TickGenerator::generate_normal()
    {
        return normal_dist_(rng_);
    }

    std::unique_ptr<uint8_t[]> TickGenerator::generate_trade_message(SymbolState &symbol, size_t &message_size)
    {
        message_size = sizeof(TradeMessage);
        auto buffer = std::make_unique<uint8_t[]>(message_size);

        TradeMessage *msg = reinterpret_cast<TradeMessage *>(buffer.get());
        msg->header.message_type = static_cast<uint16_t>(MessageType::TRADE);
        msg->header.symbol_id = symbol.symbol_id;
        msg->header.sequence_number = sequence_number_++;
        msg->header.timestamp = get_timestamp_ns();

        msg->payload.price = symbol.current_price;
        msg->payload.quantity = static_cast<uint32_t>(100 + uniform_dist_(rng_) * 9900);

        symbol.volume += msg->payload.quantity;

        set_checksum(msg, message_size);

        return buffer;
    }

    std::unique_ptr<uint8_t[]> TickGenerator::generate_quote_message(SymbolState &symbol, size_t &message_size)
    {
        message_size = sizeof(QuoteMessage);
        auto buffer = std::make_unique<uint8_t[]>(message_size);

        QuoteMessage *msg = reinterpret_cast<QuoteMessage *>(buffer.get());
        msg->header.message_type = static_cast<uint16_t>(MessageType::QUOTE);
        msg->header.symbol_id = symbol.symbol_id;
        msg->header.sequence_number = sequence_number_++;
        msg->header.timestamp = get_timestamp_ns();

        double half_spread = symbol.current_price * symbol.bid_ask_spread / 2.0;
        msg->payload.bid_price = symbol.current_price - half_spread;
        msg->payload.ask_price = symbol.current_price + half_spread;
        msg->payload.bid_quantity = static_cast<uint32_t>(100 + uniform_dist_(rng_) * 9900);
        msg->payload.ask_quantity = static_cast<uint32_t>(100 + uniform_dist_(rng_) * 9900);

        set_checksum(msg, message_size);

        return buffer;
    }

    uint64_t TickGenerator::get_timestamp_ns() const
    {
        return mdfh::get_timestamp_ns();
    }

} // namespace mdfh
