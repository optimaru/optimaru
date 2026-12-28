#ifndef MS_SCORE_CONSTRAINT_LARGER_ROOM_CAPACITY_COST_HPP
#define MS_SCORE_CONSTRAINT_LARGER_ROOM_CAPACITY_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Fills large rooms first and leaves small ones for the meetings that fit only there. Raw cost per
// meeting = the capacity difference to every larger room, summed (computed by
// ScoreCalculator::prepare).
struct LargerRoomCapacityCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LargerRoomCapacityCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("largerRoomCapacityCost", weight, kDefaultLevel) {}
    double assignmentCost(const MeetingSchedule& schedule, int unit,
                          int /*assignmentIndex*/) const override {
        return static_cast<double>(schedule.largerRoomPenalty[schedule.roomIndexOf(unit)]);
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_LARGER_ROOM_CAPACITY_COST_HPP
