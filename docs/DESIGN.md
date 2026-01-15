# Design Document

## Architecture

```
┌─────────────────────────────────────┐
│   Exchange Simulator (Server)       │
│  ┌─────────────────────────────┐   │
│  │ TickGenerator               │   │
│  │  - GBM price generation     │   │
│  │  - 70% Quote / 30% Trade    │   │
│  └─────────────────────────────┘   │
│  ┌─────────────────────────────┐   │
│  │ ClientManager               │   │
│  │  - Per-client subscriptions │   │
│  │  - Non-blocking broadcast   │   │
│  └─────────────────────────────┘   │
│  ┌─────────────────────────────┐   │
│  │ epoll event loop            │   │
│  │  - Edge-triggered mode      │   │
│  │  - 1ms timeout for ticks    │   │
│  └─────────────────────────────┘   │
└──────────────┬──────────────────────┘
               │ TCP (Binary Protocol)
               ↓
┌─────────────────────────────────────┐
│   Feed Handler (Client)             │
│  ┌─────────────────────────────┐   │
│  │ MarketDataSocket            │   │
│  │  - Non-blocking TCP         │   │
│  │  - Auto reconnection        │   │
│  └─────────────────────────────┘   │
│  ┌─────────────────────────────┐   │
│  │ ByteRingBuffer              │   │
│  │  - Handles fragmentation    │   │
│  │  - Zero-copy where possible │   │
│  └─────────────────────────────┘   │
│  ┌─────────────────────────────┐   │
│  │ EpollReactor                │   │
│  │  - Callback dispatch        │   │
│  │  - EPOLLIN | EPOLLERR       │   │
│  └─────────────────────────────┘   │
└─────────────────────────────────────┘
```

## Server

### Event Loop (ExchangeSimulator::run)

```
while (running):
    now = steady_clock::now()

    # Rate-controlled tick generation
    elapsed = now - last_tick_time
    ticks_to_generate = (elapsed * tick_rate) / 1e6

    for i in ticks_to_generate:
        generate_and_broadcast()

    # Periodic heartbeat (1 second)
    if (now - last_heartbeat >= 1s):
        broadcast_heartbeat()

    # Process socket events
    epoll_wait(1ms timeout)
    for event in events:
        if server_fd: handle_new_connection()
        elif EPOLLRDHUP: handle_disconnect()
        elif EPOLLIN: handle_client_data()  # subscriptions
```

### Tick Generation (TickGenerator)

**GBM Formula:**
```
dS = μ*S*dt + σ*S*√dt*dW
```

- μ (drift) = 0.0 (neutral market)
- σ (volatility) = 0.01 to 0.06 (randomized per symbol)
- dt = 0.001
- dW = normal distribution sample

**Message Distribution:**
- 70% Quote messages
- 30% Trade messages

**Symbol Initialization:**
- Price: 100 to 5000 (randomized)
- Volatility: 1% to 6%
- Bid-ask spread: 0.05% to 0.2%

### Client Management (ClientManager)

**Subscription Filtering:**
- Per-client set of subscribed symbol IDs
- `broadcast_to_symbol()` checks subscription before send
- No subscription = receive all symbols

**Non-blocking Send:**
```cpp
ssize_t sent = send(fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);
if (sent != len) mark_slow_consumer(fd);
```

- MSG_NOSIGNAL: No SIGPIPE on closed connection
- MSG_DONTWAIT: Return immediately if would block
- Slow consumers marked but not disconnected

## Client

### Socket (MarketDataSocket)

**Connection:**
1. Create socket (AF_INET, SOCK_STREAM)
2. Set non-blocking (O_NONBLOCK)
3. Connect (returns EINPROGRESS)
4. select() wait for writable
5. Check SO_ERROR for result
6. Set TCP_NODELAY

**Receive:**
```cpp
ssize_t n = recv(fd, buf, len, MSG_DONTWAIT);
if (n > 0) return n;        // Data received
if (n == 0) return -1;      // Peer closed
if (EAGAIN) return 0;       // Would block
return -1;                  // Error
```

**Reconnection:**
- Exponential backoff: delay = base * 2^attempt
- Max delay capped at 10 seconds

### Message Processing (FeedHandler)

**Ring Buffer Flow:**
```
1. recive() into rx_.write_ptr()
2. rx_.commit_write(n)
3. while (rx_.readable_bytes() >= sizeof(uint16_t)):
     - Peek message type
     - Get expected size from type
     - If enough bytes: handle_message()
     - rx_.consume(msg_size)
4. continue untill buffer drained
```

**Message Handling:**
1. Validate checksum (XOR of all bytes before checksum)
2. Check sequence number for gaps
3. Dispatch to callback (trade_cb_ or quote_cb_)

### Event Loop (main.cpp)

```cpp
EpollReactor reactor;
FeedHandler handler(config);

handler.connect();
handler.subscribe(symbol_ids);

reactor.add(handler.get_fd(), EPOLLIN | EPOLLERR | EPOLLET, callback, &handler);

while (running):
    reactor.wait(1s);
    // Rate statistics printed every second
```

## Concurrency

### Server
- Single-threaded event loop
- No locks needed (single thread accesses all data)
- Atomic flags for shutdown signal

### Client
- Main thread: epoll_wait + message processing
- Atomic counters for statistics (relaxed ordering)
- Callbacks invoked from main thread

### Memory Ordering
- `memory_order_relaxed` for statistics counters
- No acquire/release needed (single-threaded processing)
