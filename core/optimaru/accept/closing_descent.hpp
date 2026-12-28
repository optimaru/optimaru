// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_ACCEPT_CLOSING_DESCENT_HPP
#define OPTIMARU_ACCEPT_CLOSING_DESCENT_HPP

#include "optimaru/settings.hpp"

namespace optimaru {

// When the final descent of a late acceptance search starts (AcceptanceSettings::closing_descent).
class ClosingDescent {
public:
    ClosingDescent(const AcceptanceSettings& acceptance, bool custom_acceptor)
        : starts_at_(1.0 - acceptance.closing_descent),
          pending_(acceptance.closing_descent > 0.0 && !custom_acceptor &&
                   acceptance.rule == AcceptanceRule::LateAcceptance) {}

    // True once: when that much of the solve is gone (`now` is StopCondition::progress()).
    bool starts(double now) {
        if (!pending_ || now < starts_at_) return false;
        pending_ = false;
        descending_ = true;
        return true;
    }
    bool descending() const { return descending_; }

private:
    double starts_at_;
    bool pending_;
    bool descending_ = false;
};

}  // namespace optimaru

#endif  // OPTIMARU_ACCEPT_CLOSING_DESCENT_HPP
