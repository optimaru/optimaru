#ifndef MNT_SCORE_CONSTRAINT_MIN_START_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_MIN_START_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days the jobs of a (start date, crew) cell start before their minStartDate:
//
//   cost(cell) = sum over its jobs of max(0, minStartDate - startDate)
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
