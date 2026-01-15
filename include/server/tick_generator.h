#pragma once

#include "common/protocol.h"
#include <cstdint>
#include <vector>
#include <random>
#include <memory>

namespace mdfh
{

struct SymbolState
{
    uint16_t symbol_id;
    double current_price;
    double volatility;
    double drift;
    double bid_ask_spread;
    uint32_t volume;
    uint64_t last_timestamp;

    SymbolState()
        : symbol_id(0),
          current_price(1000.0),
          volatility(0.02),
          drift(0.0),
          bid_ask_spread(0.001),
          volume(0),
          last_timestamp(0) {}
};

class TickGenerator
{
public:
    explicit TickGenerator(size_t num_symbols);
    ~TickGenerator() = default;

    TickGenerator(const TickGenerator &) = delete;
    TickGenerator &operator=(const TickGenerator &) = delete;

    std::unique_ptr<uint8_t[]> generate_tick(uint16_t symbol_id, size_t &message_size);
    std::unique_ptr<uint8_t[]> generate_random_tick(size_t &message_size);
    std::unique_ptr<uint8_t[]> generate_heartbeat(size_t &message_size);

    const SymbolState &get_symbol_state(uint16_t symbol_id) const;
    size_t get_num_symbols() const { return symbols_.size(); }
    uint64_t get_sequence_number() const { return sequence_number_; }

private:
    std::vector<SymbolState> symbols_;
    uint64_t sequence_number_;

    std::mt19937_64 rng_;
    std::normal_distribution<double> normal_dist_;
    std::uniform_real_distribution<double> uniform_dist_;

    static constexpr double dt_ = 0.001;

    void initialize_symbol(SymbolState &symbol, uint16_t id);
    void update_price_gbm(SymbolState &symbol);
    double generate_normal();

    std::unique_ptr<uint8_t[]> generate_trade_message(SymbolState &symbol, size_t &message_size);
    std::unique_ptr<uint8_t[]> generate_quote_message(SymbolState &symbol, size_t &message_size);

    uint64_t get_timestamp_ns() const;
};

} // namespace mdfh
