#ifndef ES_SCORE_CONSTRAINT_DAY_PRESENCE_CONSTRAINT_HPP
#define ES_SCORE_CONSTRAINT_DAY_PRESENCE_CONSTRAINT_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// Base of the costs on runs of worked days. A day counts once, whatever the number of shifts that
// start on it.
struct DayPresenceConstraint : EsUnitConstraint {
    DayPresenceConstraint(std::string name, double weight, optimaru::Level level)
        : EsUnitConstraint(std::move(name), weight, level) {}
    void on_reset(const EmployeeSchedule& s) override {
        horizon_ = 0;
        day_.resize(s.shifts.size());
        for (std::size_t i = 0; i < s.shifts.size(); ++i) {
            day_[i] = static_cast<std::int32_t>(s.shifts[i].startDay);
            horizon_ = std::max(horizon_, day_[i] + 1);
        }
        worked_.assign(horizon_, 0);
        pinned_.assign(horizon_, 0);
    }
    double cost(const EmployeeSchedule& s, int /*unit*/,
                const std::vector<int>& members) const override {
        for (int i : members) {
            worked_[day_[i]] = 1;
            if (s.shifts[i].pinned) pinned_[day_[i]] = 1;
        }
        double c = 0;
        std::int32_t run = 0;
        bool allPinned = true;  // the run so far has only pinned shifts
        for (std::int32_t d = 0; d < horizon_; ++d) {
            if (worked_[d]) {
                ++run;
                if (!pinned_[d]) allPinned = false;
            } else if (run > 0) {
                if (!allPinned)
                    c += runCost(run, /*touchesEnd=*/false);  // pinned days only: skipped
                run = 0;
                allPinned = true;
            }
        }
        if (run > 0 && !allPinned) c += runCost(run, /*touchesEnd=*/true);
        for (int i : members) {
            worked_[day_[i]] = 0;
            pinned_[day_[i]] = 0;  // restore the scratch
        }
        return c;
    }
    // The cost of a run of `len` worked days in a row. `touchesEnd`: the run reaches the last day
    // and may continue after it, so a minimum does not charge it.
    virtual double runCost(std::int32_t len, bool touchesEnd) const = 0;

protected:
    std::vector<std::int32_t> day_;     // shift -> start day
    mutable std::vector<char> worked_;  // scratch, always zeroed after use
    mutable std::vector<char> pinned_;  // scratch: the day has a pinned shift
    std::int32_t horizon_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_DAY_PRESENCE_CONSTRAINT_HPP
