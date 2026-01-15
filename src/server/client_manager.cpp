#include "server/client_manager.h"
#include <algorithm>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <iostream>

namespace mdfh
{

    ClientManager::ClientManager()
        : total_messages_sent_(0),
          total_bytes_sent_(0) {}

    ClientManager::~ClientManager()
    {
        for (const auto &pair : clients_)
        {
            close(pair.first);
        }
    }

    bool ClientManager::add_client(int client_fd)
    {
        clients_.emplace(client_fd, ClientInfo(client_fd));
        return true;
    }

    void ClientManager::remove_client(int client_fd)
    {
        clients_.erase(client_fd);
        subscriptions_.erase(client_fd);
        close(client_fd);
    }

    size_t ClientManager::broadcast_message(const void *data, size_t len)
    {
        size_t success_count = 0;

        for (auto &pair : clients_)
        {
            if (send_to_client(pair.first, data, len))
            {
                success_count++;
            }
        }

        return success_count;
    }

    size_t ClientManager::broadcast_to_symbol(uint16_t symbol_id, const void *data, size_t len)
    {
        size_t success_count = 0;

        for (auto &[client_fd, _] : clients_)
        {
            if (is_subscribed(client_fd, symbol_id))
            {
                if (send_to_client(client_fd, data, len))
                {
                    success_count++;
                }
                else
                {
                    std::cerr << "client with fd" << client_fd << "missed message for symbol " << symbol_id << "\n";
                }
            }
        }

        return success_count;
    }

    bool ClientManager::send_to_client(int client_fd, const void *data, size_t len)
    {
        ssize_t sent = send(client_fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);

        if (sent == static_cast<ssize_t>(len))
        {
            auto it = clients_.find(client_fd);
            if (it != clients_.end())
            {
                it->second.messages_sent++;
                it->second.bytes_sent += len;
            }
            total_messages_sent_++;
            total_bytes_sent_ += len;
            return true;
        }

        if (sent >= 0)
        {
            mark_slow_consumer(client_fd);
            return false;
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK)
        {
            mark_slow_consumer(client_fd);
        }

        return false;
    }

    bool ClientManager::handle_subscription(int client_fd, const uint16_t *symbol_ids, size_t count)
    {
        if (clients_.find(client_fd) == clients_.end())
            return false;

        if (count == 0 || symbol_ids == nullptr)
        {
            subscriptions_.erase(client_fd);
            return true;
        }

        auto &sub_set = subscriptions_[client_fd];
        sub_set.clear();

        for (size_t i = 0; i < count; ++i)
        {
            sub_set.insert(symbol_ids[i]);
            std::cout << "for client fd:" << client_fd << " , subscription added for " << symbol_ids[i] << std::endl;
        }

        return true;
    }

    const ClientInfo *ClientManager::get_client_info(int client_fd) const
    {
        auto it = clients_.find(client_fd);
        return (it != clients_.end()) ? &it->second : nullptr;
    }

    size_t ClientManager::get_client_count() const
    {
        return clients_.size();
    }

    std::vector<int> ClientManager::get_client_fds() const
    {
        std::vector<int> fds;
        fds.reserve(clients_.size());
        for (const auto &pair : clients_)
        {
            fds.push_back(pair.first);
        }
        return fds;
    }

    uint64_t ClientManager::get_total_messages_sent() const
    {
        return total_messages_sent_;
    }

    uint64_t ClientManager::get_total_bytes_sent() const
    {
        return total_bytes_sent_;
    }

    void ClientManager::mark_slow_consumer(int client_fd)
    {
        auto it = clients_.find(client_fd);
        if (it != clients_.end())
        {
            it->second.is_slow = true;
        }
    }

    bool ClientManager::is_slow_consumer(int client_fd) const
    {
        auto it = clients_.find(client_fd);
        return (it != clients_.end()) ? it->second.is_slow : false;
    }

    std::vector<int> ClientManager::get_slow_consumers() const
    {
        std::vector<int> slow;
        for (const auto &pair : clients_)
        {
            if (pair.second.is_slow)
            {
                slow.push_back(pair.first);
            }
        }
        return slow;
    }

    bool ClientManager::is_subscribed(int client_fd, uint16_t symbol_id) const
    {
        auto it = subscriptions_.find(client_fd);
        if (it == subscriptions_.end())
            return true;
        return it->second.count(symbol_id) > 0;
    }

} // namespace mdfh
