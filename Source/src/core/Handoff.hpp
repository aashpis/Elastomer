/**
 * @file Handoff.hpp
 * @brief Lock-free transfer of heap objects from a control thread to the audio thread.
 */
#pragma once
#include <atomic>
#include <memory>

namespace elasto {

/**
 * Passes ownership of large objects (patterns, wavetables) to the audio thread.
 *
 * The audio thread never allocates, frees, locks or waits: it swaps pointers, and the object it stops using is parked
 * until a control thread deletes it. publish() may be called from any number of control threads.
 */
template <class T>
class Handoff {
public:
    Handoff() = default;
    Handoff(const Handoff&) = delete;
    Handoff& operator=(const Handoff&) = delete;

    ~Handoff() {
        delete pending_.exchange(nullptr);
        delete retired_.exchange(nullptr);
    }

    /// Control thread: offers a new object. An earlier one that was never picked up is discarded.
    void publish(std::unique_ptr<T> next) {
        delete retired_.exchange(nullptr, std::memory_order_acquire);
        delete pending_.exchange(next.release(), std::memory_order_acq_rel);
    }

    /// Audio thread: true if something waits to be collected.
    bool isPending() const { return pending_.load(std::memory_order_relaxed) != nullptr; }

    /// Audio thread: replaces `current` if something new was published. Returns true when it changed.
    bool collect(std::unique_ptr<T>& current) {
        if (pending_.load(std::memory_order_relaxed) == nullptr)
            return false;
        if (retired_.load(std::memory_order_acquire) != nullptr)
            return false; // the slot for the old object is still taken; try again next block
        std::unique_ptr<T> next(pending_.exchange(nullptr, std::memory_order_acquire));
        if (!next)
            return false;
        current.swap(next);
        retired_.store(next.release(), std::memory_order_release);
        return true;
    }

private:
    std::atomic<T*> pending_{nullptr};
    std::atomic<T*> retired_{nullptr};
};

} // namespace elasto
