#ifndef MNT_SCORE_CONSTRAINT_AFTER_IDEAL_END_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_AFTER_IDEAL_END_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days the jobs of a (start date, crew) cell end after their idealEndDate:
//
//   cost(cell) = sum over its jobs of max(0, endDate - idealEndDate)
//
// The weight makes it the first soft cost the search clears.
struct AfterIdealEndDateCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 1000000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AfterIdealEndDateCost(double weight = kDefaultWeight)
        : PerJobConstraint("afterIdealEndDateCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return job.idealEndDate != kNoDate && days.end > job.idealEndDate
                       ? days.end - job.idealEndDate
                       : 0;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_AFTER_IDEAL_END_DATE_COST_HPP
