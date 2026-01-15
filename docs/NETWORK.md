# Network Implementation

## Server (ExchangeSimulator)

### Socket Setup

```cpp
server_fd_ = socket(AF_INET, SOCK_STREAM, 0);

// Allow address reuse
setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
setsockopt(server_fd_, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt));

// Disable Nagle's algorithm
setsockopt(server_fd_, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));

// Non-blocking mode
fcntl(server_fd_, F_SETFL, flags | O_NONBLOCK);

bind(server_fd_, &addr, sizeof(addr));
listen(server_fd_, SOMAXCONN);
```

### epoll Setup

```cpp
epoll_fd_ = epoll_create1(0);

struct epoll_event ev{};
ev.events = EPOLLIN | EPOLLET;  // Edge-triggered
ev.data.fd = server_fd_;

epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, server_fd_, &ev);
```

### Connection Handling

Edge-triggered mode requires accepting all pending connections:

```cpp
void handle_new_connection()
{
    while (true)
    {
        int client_fd = accept(server_fd_, &client_addr, &addr_len);

        if (client_fd < 0)
        {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;  // No more pending
            break;
        }

        // Set non-blocking and TCP_NODELAY
        fcntl(client_fd, F_SETFL, flags | O_NONBLOCK);
        setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));

        // Add to epoll
        ev.events = EPOLLIN | EPOLLET | EPOLLRDHUP;
        epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, client_fd, &ev);

        client_manager_->add_client(client_fd);
    }
}
```

### Broadcasting

```cpp
bool send_to_client(int client_fd, const void *data, size_t len)
{
    ssize_t sent = send(client_fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);

    if (sent == len)
        return true;

    if (sent >= 0 || errno == EAGAIN || errno == EWOULDBLOCK)
        mark_slow_consumer(client_fd);

    return false;
}
```
- `MSG_DONTWAIT`: Non-blocking, returns immediately

### Slow Consumer Detection

Partial sends or EAGAIN indicate slow consumer:
- Client marked as slow
- Messages dropped for that client
- Client not disconnected (policy choice)

## Client (MarketDataSocket)

### Non-blocking Connect

```cpp
socket_fd_ = socket(AF_INET, SOCK_STREAM, 0);
fcntl(socket_fd_, F_SETFL, flags | O_NONBLOCK);

int ret = connect(socket_fd_, &addr, sizeof(addr));
if (ret < 0 && errno == EINPROGRESS)
{
    // Wait for connection with select()
    fd_set writefds;
    FD_SET(socket_fd_, &writefds);
    select(socket_fd_ + 1, nullptr, &writefds, nullptr, &tv);

    // Check result
    int error;
    getsockopt(socket_fd_, SOL_SOCKET, SO_ERROR, &error, &len);
    if (error != 0) return false;
}

setsockopt(socket_fd_, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));
```

### Non-blocking Receive

```cpp
ssize_t receive(void *buffer, size_t max_len)
{
    ssize_t n = recv(socket_fd_, buffer, max_len, MSG_DONTWAIT);

    if (n > 0) return n;          // Data received
    if (n == 0) return -1;        // Peer closed
    if (errno == EAGAIN or EWOULDBLOCK) return 0;  // Would block
    return -1;                    // Error
}
```

### Reconnection with Backoff

```cpp
bool reconnect(uint32_t max_retries, uint32_t base_delay_ms)
{
    disconnect();

    for (uint32_t attempt = 0; attempt < max_retries; ++attempt)
    {
        if (attempt > 0)
        {
            uint32_t delay = base_delay_ms * (1 << (attempt - 1));
            delay = std::min(delay, 10000u);
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        }

        if (connect(host_, port_))
            return true;
    }
    return false;
}
```

Backoff schedule:
- Attempt 1: immediate
- Attempt 2: 100ms
- Attempt 3: 200ms
- Attempt 4: 400ms
- Max: 10 seconds


## EpollReactor

Wrapper for epoll operations:

```cpp
class EpollReactor
{
    using Callback = void (*)(int fd, uint32_t events, void *user);

    void add(int fd, uint32_t events, Callback cb, void *user);
    void modify(int fd, uint32_t events);
    void remove(int fd);
    void wait(int timeout_ms);
};
```

Usage:

```cpp
EpollReactor reactor;
reactor.add(fd, EPOLLIN | EPOLLERR | EPOLLET, callback, user_data);

while (running)
    reactor.wait(1000);
```

## Error Handling

### Server Errors
- `accept()` EAGAIN: No more pending connections (expected in ET mode)
- `send()` EAGAIN: Client buffer full (mark slow)
- `EPOLLRDHUP`: Client disconnected (cleanup)

### Client Errors
- `connect()` EINPROGRESS: Normal for non-blocking (wait with select)
- `recv()` returns 0: Peer closed connection
- `recv()` EAGAIN: No data available (normal)
- Other errors: Trigger reconnection

### Application Errors
- Checksum mismatch: Log and drop message
- Sequence gap: Log warning, continue processing
- Unknown message type: Clear buffer, log error
