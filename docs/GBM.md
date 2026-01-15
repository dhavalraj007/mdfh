# Geometric Brownian Motion

## Mathematical Model

### SDE Formulation
```
dS = μ * S * dt + σ * S * dW
```

- **S**: Current price
- **μ** (mu): Drift coefficient (expected return)
- **σ** (sigma): Volatility coefficient
- **dt**: Time step
- **dW**: Wiener process increment

### Discretization
```
S(t+dt) = S(t) + μ*S(t)*dt + σ*S(t)*√dt*Z
```
Where Z ~ N(0, 1) standard normal.

## Implementation

### TickGenerator::update_price_gbm

```cpp
void update_price_gbm(SymbolState &symbol)
{
    double dW = normal_dist_(rng_);
    double drift_term = symbol.drift * symbol.current_price * dt_;
    double volatility_term = symbol.volatility * symbol.current_price * std::sqrt(dt_) * dW;

    symbol.current_price += drift_term + volatility_term;

    if (symbol.current_price < 0.01)
        symbol.current_price = 0.01;
}
```

### Parameters

| Parameter | Value | Notes |
|-----------|-------|-------|
| dt | 0.001 | Time step |
| μ (drift) | 0.0 | Neutral market |
| σ (volatility) | 0.01-0.06 | Randomized per symbol |
| Initial price | 100-5000 | Randomized |
| Bid-ask spread | 0.05%-0.2% | Percentage of price |

### Symbol Initialization

```cpp
void initialize_symbol(SymbolState &symbol, uint16_t id)
{
    symbol.symbol_id = id;
    symbol.current_price = 100.0 + uniform_dist_(rng_) * 4900.0;
    symbol.volatility = 0.01 + uniform_dist_(rng_) * 0.05;
    symbol.drift = 0.0;
    symbol.bid_ask_spread = 0.0005 + uniform_dist_(rng_) * 0.0015;
    symbol.volume = 0;
    symbol.last_timestamp = get_timestamp_ns();
}
```

### Quote Generation

```cpp
double half_spread = symbol.current_price * symbol.bid_ask_spread / 2.0;
msg->payload.bid_price = symbol.current_price - half_spread;
msg->payload.ask_price = symbol.current_price + half_spread;
msg->payload.bid_quantity = 100 + uniform_dist_(rng_) * 9900;
msg->payload.ask_quantity = 100 + uniform_dist_(rng_) * 9900;
```

### Message Distribution

- 70% Quote messages
- 30% Trade messages

```cpp
if (uniform_dist_(rng_) < 0.3)
    return generate_trade_message(symbol, message_size);
else
    return generate_quote_message(symbol, message_size);
```

## Random Number Generation

Uses C++ standard library:

```cpp
std::mt19937_64 rng_(std::random_device{}());
std::normal_distribution<double> normal_dist_(0.0, 1.0);
std::uniform_real_distribution<double> uniform_dist_(0.0, 1.0);
```

Price is bounded below at 0.01 to prevent negative values.
