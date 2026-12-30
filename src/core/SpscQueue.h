#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace am {

// One producer and one consumer. A spare slot distinguishes full from empty.
template<class T, std::size_t Capacity>
class SpscQueue {
    static_assert(Capacity > 0);
    std::array<T, Capacity + 1> storage{};
    alignas(64) std::atomic<std::size_t> head{0};
    alignas(64) std::atomic<std::size_t> tail{0};

public:
    bool push(const T &value) {
        const auto index = head.load(std::memory_order_relaxed);
        const auto next = (index + 1) % storage.size();
        if (next == tail.load(std::memory_order_acquire))
            return false;
        storage[index] = value;
        head.store(next, std::memory_order_release);
        return true;
    }

    bool pop(T &value) {
        const auto index = tail.load(std::memory_order_relaxed);
        if (index == head.load(std::memory_order_acquire))
            return false;
        value = storage[index];
        tail.store((index + 1) % storage.size(), std::memory_order_release);
        return true;
    }
};
}
