#ifndef MNT_SCORE_CONSTRAINT_BEFORE_IDEAL_END_DATE_COST_HPP
#define MNT_SCORE_CONSTRAINT_BEFORE_IDEAL_END_DATE_COST_HPP

#include "mnt/score/constraint/common.hpp"

namespace mnt {

// Calendar days the jobs of a (start date, crew) cell end before their idealEndDate:
//
//   cost(cell) = sum over its jobs of max(0, idealEndDate - endDate)
//
// Early maintenance wastes a little service life, so it is the cheapest soft cost.
struct BeforeIdealEndDateCost final : PerJobConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BeforeIdealEndDateCost(double weight = kDefaultWeight)
        : PerJobConstraint("beforeIdealEndDateCost", weight, kDefaultLevel) {}
    std::int64_t jobCost(const Job& job, detail::JobDays days) const override {
        return job.idealEndDate != kNoDate && days.end < job.idealEndDate
                       ? job.idealEndDate - days.end
                       : 0;
    }
};

}  // namespace mnt

#endif  // MNT_SCORE_CONSTRAINT_BEFORE_IDEAL_END_DATE_COST_HPP
