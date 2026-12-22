#ifndef MNT_SCORE_CONSTRAINT_MAX_END_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_MAX_END_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Hard, weight 1: maxEndDateCost — the calendar days a job ends after the
// latest date it may end on. Raw cost per (start date, crew) cell = the
// summed days by which its jobs' (exclusive) end date passes their
// maxEndDate; 0 = every job there ends in time (or has no maxEndDate).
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
