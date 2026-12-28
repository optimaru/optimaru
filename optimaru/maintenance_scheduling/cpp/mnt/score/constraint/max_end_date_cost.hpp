#ifndef MNT_SCORE_CONSTRAINT_MAX_END_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_MAX_END_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days the jobs of a (start date, crew) cell end after their maxEndDate:
//
//   cost(cell) = sum over its jobs of max(0, endDate - maxEndDate)
struct MaxEndDateCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaxEndDateCost(double weight = kDefaultWeight)
        : PerJobConstraint("maxEndDateCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return job.maxEndDate != kNoDate && days.end > job.maxEndDate ? days.end - job.maxEndDate
                                                                      : 0;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_MAX_END_DATE_COST_HPP
