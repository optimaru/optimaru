#ifndef SLS_SCORE_CONSTRAINT_WORKDAY_CLASSIC_MATCHES_COST_HPP
#define SLS_SCORE_CONSTRAINT_WORKDAY_CLASSIC_MATCHES_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Classic matches (derbies) in a round that is neither a weekend nor a holiday:
//
//   cost(round) = its classic matches if it is a workday round, else 0
//
// The default weight is worth a long detour in km.
struct WorkdayClassicMatchesCost final : PerMatchConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit WorkdayClassicMatchesCost(double weight = kDefaultWeight)
        : PerMatchConstraint("workdayClassicMatchesCost", weight, kDefaultLevel) {}
    double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const override {
        return schedule.matches[matchIndex].classicMatch && !schedule.rounds[unit].weekendOrHoliday
                       ? 1.0
                       : 0.0;
    }
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_WORKDAY_CLASSIC_MATCHES_COST_HPP
