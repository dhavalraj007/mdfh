# Answers to Critical Thinking Questions

## Exchange Simulator Questions

### 1. How do you efficiently broadcast to multiple clients without blocking?

**Answer**:
- Non-blocking send() with MSG_DONTWAIT flag
- Iterate through all clients, send to each
- Handle EAGAIN/EWOULDBLOCK by marking client as slow
- should disconnect slow consumers

### 2. What happens when a client's TCP send buffer fills up?

**Answer**:
- send() returns -1 with errno = EAGAIN/EWOULDBLOCK
- Need to detect this and mark client as "slow consumer"
- other Opts: buffer messages per client, drop messages, or disconnect slow client

### 3. How do you ensure fair distribution when some clients are slower?

**Answer**:
In real life exchange doesnt wait for any specific client as they mostly use udp (thus no flow control). but here we can use per client msg queues to deal with slow consumers and disconnect consumers which are slow beyond threshold.

### 4. How would you handle 1000+ concurrent client connections?

**Answer**:
- epoll can handle that many connections (currently implemented)
- Broadcast thread pool for parallel sending for mutiple connections
- Shared memory for read-only broadcast
- if same user requires multiple symbols data then maybe we can use mutiple connections per user

## TCP Client Socket Questions

### 1. Why use epoll edge-triggered instead of level-triggered for feed handler?

**Answer**:
edge-triggered is more efficient becuase it causes fewer wakeups then 
level-triggered.

### 2. How do you handle the case where recv() returns EAGAIN/EWOULDBLOCK?

**Answer**:
1. Save any partial data in internal ring buffer
2. Return to epoll_wait()
3. Continue when more data arrives
4. Ensure proper state management

### 3. What happens if the kernel receive buffer fills up?

**Answer**:

TCP flow control will start acting in, server's send() will block or return EAGAIN,
in our current implementation connection would be marked as slow from server perspective. client needs to call recv() more frequently to drain the recievebuffer.

### 4. How do you detect a silent connection drop (no FIN/RST)?

**Answer**:  application-level heartbeats

## Binary Protocol Parser Questions

### 1. How do you buffer incomplete messages across multiple recv() calls efficiently?

**Answer**: use internal ring buffer(ByteRingBuffer) to buffer messages untill entire msg is recieved.

### 2. What happens when you detect a sequence gap - drop it or request retransmission?

**Answer**: in real systems we might need tcp/solace recovery because even missing a single sequence number might cause order book to be incosistent. but here exchange simulator doesnt support that so we currently log and continue.


### 3. How would you handle messages arriving out of order?

**Answer**: we can start recovery the minute we recieve out of order packets, or assume that we will always recieve in order packets and rebuild entire orderbook from scratch when that happens or use some sort of algorithm to serialize the packets in order but that would induce latency on the hot path if the algo is slow. here TCP gurantees ordering but in real exchanges where udp is used technically we could get out of order packets.

### 4. How do you prevent buffer overflow with malicious large message lengths?

**Answer**: validate messages