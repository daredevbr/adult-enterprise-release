// Bounded handoff between independent pose workers and the script thread.
// A busy slot costs a sample. No reader copies a payload while it's changing.
#pragma once

#include <atomic>
#include <cmath>
#include <type_traits>

namespace ae::game {

template<class T>
class PoseSample {
    static_assert(std::is_trivially_copyable_v<T>);
    mutable std::atomic_flag busy_{};
    T last_{};
    bool present_{};

public:
    bool publish(const T& value) noexcept {
        if (busy_.test_and_set(std::memory_order_acquire)) return false;
        // Late callers must not overwrite newer measurements. All producers
        // use the same monotonic clock including across scene boundaries.
        const bool accept = std::isfinite(value.seconds) && value.seconds >= last_.seconds;
        if (accept) {
            last_ = value;
            present_ = true;
        }
        busy_.clear(std::memory_order_release);
        return accept;
    }

    bool read(T& out) const noexcept {
        if (busy_.test_and_set(std::memory_order_acquire)) return false;
        const bool available = present_;
        if (available) out = last_;
        busy_.clear(std::memory_order_release);
        return available;
    }

    bool take(T& out, double now) noexcept {
        if (busy_.test_and_set(std::memory_order_acquire)) return false;
        const bool available = present_ && last_.seconds <= now;
        if (available) {
            out = last_;
            present_ = false;
        }
        busy_.clear(std::memory_order_release);
        return available;
    }
};

} // namespace ae::game
