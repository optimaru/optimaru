#ifndef MNT_SCORE_CONSTRAINT_MIN_START_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_MIN_START_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Hard, weight 1: minStartDateCost — the calendar days a job starts before
// the earliest date it may start on. Raw cost per (start date, crew) cell =
// the summed days by which its jobs' start date falls before their
// minStartDate; 0 = every job there starts in time (or has no minStartDate).
struct MinStartDateCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MinStartDateCost(double weight = kDefaultWeight)
        : PerJobConstraint("minStartDateCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return job.minStartDate != kNoDate && days.start < job.minStartDate
                       ? job.minStartDate - days.start
                       : 0;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_MIN_START_DATE_COST_HPP
