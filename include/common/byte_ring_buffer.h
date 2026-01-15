#pragma once
#include <vector>
#include <cstddef>
#include <cstring>
#include <algorithm>
#include <cstdint>

class ByteRingBuffer
{
public:
    explicit ByteRingBuffer(size_t capacity)
        : buffer_(capacity), capacity_(capacity) {}

    uint8_t *write_ptr() { return buffer_.data() + write_pos_; }
    size_t writable_bytes() const { return std::min(capacity_ - size_,
                                                    capacity_ - write_pos_); }

    void commit_write(size_t n)
    {
        write_pos_ = (write_pos_ + n) % capacity_;
        size_ += n;
    }

    const uint8_t *read_ptr() const { return buffer_.data() + read_pos_; }
    size_t readable_bytes() const { return size_; }
    size_t contiguous_readable() const
    {
        return std::min(size_, capacity_ - read_pos_);
    }

    void consume(size_t n)
    {
        read_pos_ = (read_pos_ + n) % capacity_;
        size_ -= n;
    }

    uint8_t peek(size_t offset) const
    {
        return buffer_[(read_pos_ + offset) % capacity_];
    }

    void copy_out(uint8_t *dst, size_t n) const
    {
        size_t first = std::min(n, capacity_ - read_pos_);
        std::memcpy(dst, buffer_.data() + read_pos_, first);
        std::memcpy(dst + first, buffer_.data(), n - first);
    }

private:
    std::vector<uint8_t> buffer_;
    size_t capacity_;

    size_t read_pos_ = 0;
    size_t write_pos_ = 0;
    size_t size_ = 0;
};
