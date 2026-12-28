#ifndef MS_SCORE_CONSTRAINT_MEETING_OVERLAP_COST_HPP
#define MS_SCORE_CONSTRAINT_MEETING_OVERLAP_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Any two meetings at the same time, whatever their rooms and attendees. Raw cost = the overlapping
// grains of every pair, summed.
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
