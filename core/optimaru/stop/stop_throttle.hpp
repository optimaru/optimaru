// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_STOP_STOP_THROTTLE_HPP
#define OPTIMARU_STOP_STOP_THROTTLE_HPP

#include <cstdint>
#include <functional>

namespace optimaru {

// The stop condition for a strategy that runs thousands of evaluations inside one move: it is asked
// once every kInterval evaluations, because it reads the clock, and stays true once it was. `stop`
// is OperatorContext::stop_requested; with null the throttle never stops.
struct StopThrottle {
    // ~1 ms of O(1) previews, a few ms of O(route) ones.
    static constexpr std::int64_t kInterval = 1024;

    void reset(const std::function<bool()>* stop_requested) {
        stop_ = stop_requested;
        next_ = kInterval;
        stopped_ = false;
    }

    // `evaluations` is the caller's running count since reset().
    bool reached(std::int64_t evaluations) {
        if (!stopped_ && stop_ != nullptr && evaluations >= next_) {
            next_ = evaluations + kInterval;
            stopped_ = (*stop_)();
        }
        return stopped_;
    }
    bool stopped() const { return stopped_; }

private:
    const std::function<bool()>* stop_ = nullptr;
    std::int64_t next_ = kInterval;
    bool stopped_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_STOP_STOP_THROTTLE_HPP
