#pragma once

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace mdfh
{

    struct ClientInfo
    {
        int fd;
        uint64_t messages_sent;
        uint64_t bytes_sent;
        uint64_t connection_time;
        bool is_slow;

        ClientInfo(int client_fd)
            : fd(client_fd),
              messages_sent(0),
              bytes_sent(0),
              connection_time(0),
              is_slow(false) {}
    };

    // Not thread-safe - must be called from single thread (is called by the simulator event loop)
    class ClientManager
    {
    public:
        ClientManager();
        ~ClientManager();

        ClientManager(const ClientManager &) = delete;
        ClientManager &operator=(const ClientManager &) = delete;

        bool add_client(int client_fd);
        void remove_client(int client_fd);

        size_t broadcast_message(const void *data, size_t len);
        size_t broadcast_to_symbol(uint16_t symbol_id, const void *data, size_t len);
        bool send_to_client(int client_fd, const void *data, size_t len);
        bool handle_subscription(int client_fd, const uint16_t *symbol_ids, size_t count);

        const ClientInfo *get_client_info(int client_fd) const;
        size_t get_client_count() const;
        std::vector<int> get_client_fds() const;
        uint64_t get_total_messages_sent() const;
        uint64_t get_total_bytes_sent() const;

        void mark_slow_consumer(int client_fd);
        bool is_slow_consumer(int client_fd) const;
        std::vector<int> get_slow_consumers() const;

    private:
        std::unordered_map<int, ClientInfo> clients_;
        std::unordered_map<int, std::unordered_set<uint16_t>> subscriptions_;

        uint64_t total_messages_sent_;
        uint64_t total_bytes_sent_;

        bool is_subscribed(int client_fd, uint16_t symbol_id) const;
    };

} // namespace mdfh
