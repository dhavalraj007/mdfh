#pragma once
#include <sys/epoll.h>
#include <unistd.h>
#include <stdexcept>
#include <cstring>
#include <unordered_map>
#include <memory>

class EpollReactor
{
public:
    using Callback = void (*)(int fd, uint32_t events, void *user);

    EpollReactor()
    {
        epoll_fd_ = ::epoll_create1(EPOLL_CLOEXEC);
        if (epoll_fd_ < 0)
            throw std::runtime_error("epoll_create1 failed: " + std::string(std::strerror(errno)));
    }

    ~EpollReactor()
    {
        if (epoll_fd_ >= 0)
            ::close(epoll_fd_);
    }

    EpollReactor(const EpollReactor &) = delete;
    EpollReactor &operator=(const EpollReactor &) = delete;

    EpollReactor(EpollReactor &&other) noexcept
        : epoll_fd_(other.epoll_fd_), entries_(std::move(other.entries_))
    {
        other.epoll_fd_ = -1;
    }

    EpollReactor &operator=(EpollReactor &&other) noexcept
    {
        if (this != &other)
        {
            if (epoll_fd_ >= 0)
                ::close(epoll_fd_);

            epoll_fd_ = other.epoll_fd_;
            entries_ = std::move(other.entries_);
            other.epoll_fd_ = -1;
        }
        return *this;
    }

    void add(int fd, uint32_t events, Callback cb, void *user)
    {
        if (entries_.find(fd) != entries_.end())
            throw std::runtime_error("fd already registered");

        auto entry = std::make_unique<Entry>(Entry{fd, cb, user});
        Entry *entry_ptr = entry.get();

        epoll_event ev{};
        ev.events = events;
        ev.data.ptr = entry_ptr;

        if (::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev) < 0)
        {
            throw std::runtime_error("epoll_ctl ADD failed: " + std::string(std::strerror(errno)));
        }

        entries_[fd] = std::move(entry);
    }

    void modify(int fd, uint32_t events)
    {
        auto it = entries_.find(fd);
        if (it == entries_.end())
            throw std::runtime_error("fd not registered");

        epoll_event ev{};
        ev.events = events;
        ev.data.ptr = it->second.get();

        if (::epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, fd, &ev) < 0)
            throw std::runtime_error("epoll_ctl MOD failed: " + std::string(std::strerror(errno)));
    }

    void remove(int fd)
    {
        auto it = entries_.find(fd);
        if (it == entries_.end())
            return;

        if (::epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr) < 0)
        {

            if (errno != EBADF && errno != ENOENT)
                throw std::runtime_error("epoll_ctl DEL failed: " + std::string(std::strerror(errno)));
        }

        entries_.erase(it);
    }

    void wait(int timeout_ms = -1)
    {
        constexpr int MAX_EVENTS = 64;
        epoll_event events[MAX_EVENTS];

        int n = ::epoll_wait(epoll_fd_, events, MAX_EVENTS, timeout_ms);

        if (n < 0)
        {
            if (errno == EINTR)
                return;
            throw std::runtime_error("epoll_wait failed: " + std::string(std::strerror(errno)));
        }

        for (int i = 0; i < n; ++i)
        {
            auto *entry = static_cast<Entry *>(events[i].data.ptr);
            entry->cb(entry->fd, events[i].events, entry->user);
        }
    }

    bool contains(int fd) const
    {
        return entries_.find(fd) != entries_.end();
    }

    size_t size() const
    {
        return entries_.size();
    }

private:
    struct Entry
    {
        int fd;
        Callback cb;
        void *user;
    };

    int epoll_fd_ = -1;

    std::unordered_map<int, std::unique_ptr<Entry>> entries_;
};