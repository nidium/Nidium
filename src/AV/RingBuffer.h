/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_ringbuffer_h__
#define av_ringbuffer_h__

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>

namespace Nidium {
namespace AV {

/*
    A queue of elements of one size between two threads : one that writes,
    one that reads, neither waits for the other. With more than one thread
    on a side, they take turns under a lock of their own.

    What is read isn't more than what was written when available() was
    asked, and what is written isn't more than what was free : the two
    counters only grow, each one changed by its side alone.
*/
class RingBuffer
{
public:
    /* |count| elements of |elementSize| bytes. valid() tells if it has its memory */
    RingBuffer(size_t elementSize, size_t count)
        : m_ElementSize(elementSize), m_Count(count),
          m_Data(static_cast<uint8_t *>(calloc(count, elementSize)))
    {
    }

    ~RingBuffer()
    {
        free(m_Data);
    }

    RingBuffer(const RingBuffer &) = delete;
    RingBuffer &operator=(const RingBuffer &) = delete;

    bool valid() const
    {
        return m_Data != nullptr;
    }

    size_t capacity() const
    {
        return m_Count;
    }

    /* Elements that can be read */
    size_t readAvailable() const
    {
        return static_cast<size_t>(m_Written.load(std::memory_order_acquire)
                                   - m_Read.load(std::memory_order_acquire));
    }

    /* Elements that can be written */
    size_t writeAvailable() const
    {
        return m_Count - this->readAvailable();
    }

    /* Returns how many elements were written : the ones there was room for */
    size_t write(const void *data, size_t count)
    {
        uint64_t written = m_Written.load(std::memory_order_relaxed);
        size_t room      = m_Count
                      - static_cast<size_t>(
                          written - m_Read.load(std::memory_order_acquire));

        if (count > room) {
            count = room;
        }

        this->copy(written, const_cast<void *>(data), count, true);
        m_Written.store(written + count, std::memory_order_release);

        return count;
    }

    /* Returns how many elements were read : the ones that were there */
    /* Copies the element that is |offset| after the next one to read, which stays. False : it isn't there */
    bool peek(void *data, size_t offset = 0)
    {
        uint64_t read = m_Read.load(std::memory_order_relaxed);
        size_t there  = static_cast<size_t>(
            m_Written.load(std::memory_order_acquire) - read);

        if (offset >= there) {
            return false;
        }

        this->copy(read + offset, data, 1, false);

        return true;
    }

    size_t read(void *data, size_t count)
    {
        uint64_t read = m_Read.load(std::memory_order_relaxed);
        size_t there  = static_cast<size_t>(
            m_Written.load(std::memory_order_acquire) - read);

        if (count > there) {
            count = there;
        }

        this->copy(read, data, count, false);
        m_Read.store(read + count, std::memory_order_release);

        return count;
    }

    /* Drops elements, as the side that reads. Returns how many */
    size_t skip(size_t count)
    {
        uint64_t read = m_Read.load(std::memory_order_relaxed);
        size_t there  = static_cast<size_t>(
            m_Written.load(std::memory_order_acquire) - read);

        if (count > there) {
            count = there;
        }

        m_Read.store(read + count, std::memory_order_release);

        return count;
    }

    /*
        Drops everything. It's a read : from the thread that writes, only
        while the one that reads is kept away.
    */
    void flush()
    {
        m_Read.store(m_Written.load(std::memory_order_acquire),
                     std::memory_order_release);
    }

private:
    void copy(uint64_t at, void *data, size_t count, bool in)
    {
        size_t start = static_cast<size_t>(at % m_Count);
        size_t first = count < m_Count - start ? count : m_Count - start;
        uint8_t *mem = static_cast<uint8_t *>(data);

        for (int part = 0; part < 2; part++) {
            uint8_t *ring = m_Data + (part == 0 ? start : 0) * m_ElementSize;
            size_t bytes  = (part == 0 ? first : count - first) * m_ElementSize;

            if (bytes == 0) {
                continue;
            }

            if (in) {
                memcpy(ring, mem, bytes);
            } else {
                memcpy(mem, ring, bytes);
            }

            mem += bytes;
        }
    }

    const size_t m_ElementSize;
    const size_t m_Count;
    uint8_t *const m_Data;

    /* Elements written and read since the beginning */
    std::atomic<uint64_t> m_Written{ 0 };
    std::atomic<uint64_t> m_Read{ 0 };
};

} // namespace AV
} // namespace Nidium

#endif
