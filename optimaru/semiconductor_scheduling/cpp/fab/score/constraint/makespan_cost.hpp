#ifndef FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
#define FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// The latest end of the lots' last route steps (not of any assignment); 0 when no lot has its last
// step assigned. One value, which is the schedule's makespan.
struct MakespanCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr Term kTerm = Term::MakespanCost;

    explicit MakespanCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("makespanCost", weight, kDefaultLevel, kTerm) {}

    // The ends of the lots whose last step is assigned.
    static std::int64_t scheduleCost(const std::vector<Time>& completions,
                                     std::vector<std::int64_t>* items) {
        Time latest = 0;
        bool any = false;
        for (Time completion : completions) {
            latest = any ? std::max(latest, completion) : completion;
            any = true;
        }
        return terms::emit(items, any ? latest : 0);
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_MAKESPAN_COST_HPP
