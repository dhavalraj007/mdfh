# Market Data Feed Handler

exchange simulator and feed handler client
![terminal output](output.png)
## Components

### Exchange Simulator (Server)
- Generates market ticks using Geometric Brownian Motion (GBM)
- epoll-based TCP server with edge-triggered mode
- Per-client symbol subscriptions
- Configurable tick rate (default: 100K msgs/sec)
- Non-blocking I/O with TCP_NODELAY

### Feed Handler (Client)
- Non-blocking TCP client with automatic reconnection
- Ring buffer for receive handling
- Callback-based message dispatch (Trade/Quote)
- Checksum validation and sequence number tracking
- epoll reactor for event handling of potentialluy supporting multiple clients

## Build

```bash
./scripts/build.sh          # Release build
./scripts/build.sh --debug  # Debug build
./scripts/build.sh --clean  # Clean build
```

Executables output to `build/`:
- `exchange_simulator` - Server
- `feed_handler` - Client

## Usage
## To run demo
this runs both server and client
```bash
./scripts/run_demo.sh
```
### Server

```bash
./build/exchange_simulator --port 9876 --symbols 100 --tick-rate 100000
```

Options:
- `--port <port>` - Server port (default: 9876)
- `--symbols <num>` - Number of symbols (default: 100)
- `--tick-rate <rate>` - Ticks per second (default: 100000)

### Client

```bash
./build/feed_handler
```

The client connects to localhost:9876, subscribes to 500 symbols, and prints received trades/quotes with periodic rate statistics.

## Project Structure

```
├── include/
│   ├── server/
│   │   ├── exchange_simulator.h
│   │   ├── tick_generator.h
│   │   └── client_manager.h
│   ├── client/
│   │   ├── feed_handler.h
│   │   └── socket.h
│   └── common/
│       ├── protocol.h
│       ├── byte_ring_buffer.h
│       └── epoll_reactor.h
├── src/
│   ├── server/
│   │   ├── exchange_simulator.cpp
│   │   ├── tick_generator.cpp
│   │   ├── client_manager.cpp
│   │   └── main.cpp
│   └── client/
│       ├── feed_handler.cpp
│       ├── socket.cpp
│       └── main.cpp
├── docs/
├── scripts/
└── CMakeLists.txt
```

## Key Classes

### Server

**ExchangeSimulator** - Main server class
- `start()` / `stop()` / `run()` - Lifecycle
- `set_tick_rate()` - Configure generation rate
- epoll event loop handles connections and tick generation all in a single thraed

**TickGenerator** - Price generation
- GBM: `dS = μ*S*dt + σ*S*dW`
- 70% Quote / 30% Trade distribution
- Per-symbol volatility and spread

**ClientManager** - Client handling
- Subscription management per client
- MSG_DONTWAIT to avoid blocking on slow clients

### Client

**MarketDataSocket** - TCP client
- Non-blocking connect with timeout
- `receive()` / `receive_atleast_n()` for data
- Exponential backoff reconnection

**FeedHandler** - Message processing
- Ring buffer for TCP stream handling
- Callback dispatch for Trade/Quote messages
- Checksum and sequence validation logs

**EpollReactor** - Simple Event loop abstraction (to potentially support multiple feed handlers or other sockets)
- `add()` / `remove()` / `modify()` file descriptors
- `wait()` dispatches to registered callbacks


## Requirements

- Linux
- C++20
- CMake 3.15+
