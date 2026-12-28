#pragma once
#include <atomic>
#include <cstdint>

namespace ae {
// One producer of operation numbers (script), concurrent pose workers.
// The ASI owns this storage for its lifetime. Late writers cannot undo newer evidence.
class PoseFence {
    std::atomic<uint64_t> seen[2]{};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
public:
    void applied(int slot, uint64_t operation, int authoredBones) noexcept {
        if (!operation || authoredBones <= 0 || (slot != 0 && slot != 1)) return;
        auto prior = seen[slot].load(std::memory_order_relaxed);
        while (prior < operation && !seen[slot].compare_exchange_weak(
            prior, operation, std::memory_order_release, std::memory_order_relaxed)) {}
    }
    bool confirmed(int slot, uint64_t operation) const noexcept {
        return operation && (slot == 0 || slot == 1) &&
               seen[slot].load(std::memory_order_acquire) == operation;
    }
};

// The script issues a fresh monotonically increasing binding for each clip/role/skeleton.
// A delayed pose job can only acknowledge its own binding. A stale receipt ages out even
// if the actor reference is still valid and no new binding has been requested.
class PoseReceipts {
    static constexpr unsigned capacity=8; // Manual playback slots, not the consumer ABI.
    static constexpr uint32_t lifetime=4;
    std::atomic<uint64_t> seen[capacity]{};
    std::atomic<uint32_t> frame{};
    uint32_t serial{};
public:
    uint32_t bind() noexcept { return ++serial; }
    void advance() noexcept { frame.fetch_add(1,std::memory_order_relaxed); }
    // A paused script can resume with the very same frame counter. Require
    // a fresh application for each binding before confirming playback again.
    void discontinuity() noexcept { frame.fetch_add(lifetime+1,std::memory_order_relaxed); }
    void applied(int slot,uint32_t binding,int authored) noexcept {
        if (unsigned(slot)>=capacity || !binding || authored<=0) return;
        auto receipt=(uint64_t(binding)<<32) | frame.load(std::memory_order_relaxed);
        auto prior=seen[slot].load(std::memory_order_relaxed);
        while ((uint32_t(prior>>32)<binding || (uint32_t(prior>>32)==binding &&
                int32_t(uint32_t(receipt)-uint32_t(prior))>0)) &&
               !seen[slot].compare_exchange_weak(prior,receipt,std::memory_order_release,
                                                 std::memory_order_relaxed)) {}
    }
    bool recent(int slot,uint32_t binding) const noexcept {
        if (!binding || unsigned(slot)>=capacity) return false;
        auto receipt=seen[slot].load(std::memory_order_acquire);
        return uint32_t(receipt>>32)==binding &&
               frame.load(std::memory_order_relaxed)-uint32_t(receipt)<=lifetime;
    }
};
}
