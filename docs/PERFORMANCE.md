# Performance Analysis

## Hardware Specification
```
CPU: AMD Ryzen 7 5800H
RAM: 16GB
OS: Linux (6.12.63-1-MANJARO)
Network: Loopback
```

- Tick rate set on 100k msgs
    - Debug mode:
        - server send throughput: 92k
        - client recieve throughput: 91k 
    - Release mode:
        - server send throughput: 99.9k
        - client recieve throughput: 99.8k 
