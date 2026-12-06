/**
 * @file	byte_queue.h
 * @brief	Fixed-size byte FIFO for Tiny KinoKey 25
 * @author Kazuki Saita <saita@kinoshita-lab.com>
 * Copyright (c) 2026 Kinoshita Laboratory All rights reserved.
 *
 * Not thread safe: push and pop from the same core, outside interrupts.
 */
#pragma once
#ifndef BYTE_QUEUE_H
#define BYTE_QUEUE_H

#include <cstddef>
#include <cstdint>

namespace kinoshita_lab::kinoshi_tiny_key_25
{
template <size_t kCapacity>
class ByteQueue
{
   public:
    size_t size() const { return size_; }
    size_t space() const { return kCapacity - size_; }
    bool empty() const { return size_ == 0; }

    /// Returns false (and drops the byte) when the queue is full.
    bool push(const uint8_t value)
    {
        if (size_ == kCapacity) {
            return false;
        }
        buffer_[(head_ + size_) % kCapacity] = value;
        ++size_;
        return true;
    }

    /// Must not be called when the queue is empty.
    uint8_t pop()
    {
        const auto value = buffer_[head_];
        head_            = (head_ + 1) % kCapacity;
        --size_;
        return value;
    }

   private:
    uint8_t buffer_[kCapacity] = {};
    size_t head_               = 0;
    size_t size_               = 0;
};
}  // namespace kinoshita_lab::kinoshi_tiny_key_25

#endif  // BYTE_QUEUE_H
