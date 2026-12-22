#ifndef MS_SCORE_CONSTRAINT_MEETING_OVERLAP_COST_HPP
#define MS_SCORE_CONSTRAINT_MEETING_OVERLAP_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Soft, weight 10: meetingOverlapCost — ANY two meetings running at the
// same time, room and attendees irrelevant. It spreads the calendar out so
// people are not forced to choose between simultaneous meetings they might
// both want to join. Raw cost (global) = the overlapping grains of every pair
// of meetings, summed; 0 = no two meetings overlap.
struct MeetingOverlapCost final : GrainOccupancyConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit MeetingOverlapCost(double weight = kDefaultWeight)
        : GrainOccupancyConstraint("meetingOverlapCost", weight, kDefaultLevel) {}

protected:
    const std::int64_t& total(const GrainOccupancy& grains) const override {
        return grains.calendarPairs();
    }
    std::int64_t total(const GrainOccupancy::Totals& totals) const override {
        return totals.calendarPairs;
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_MEETING_OVERLAP_COST_HPP
