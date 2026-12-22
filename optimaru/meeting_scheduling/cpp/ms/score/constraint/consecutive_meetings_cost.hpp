#ifndef MS_SCORE_CONSTRAINT_CONSECUTIVE_MEETINGS_COST_HPP
#define MS_SCORE_CONSTRAINT_CONSECUTIVE_MEETINGS_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Soft, weight 100: consecutiveMeetingsCost — two meetings scheduled back to
// back with no grain in between, whatever their rooms and attendees. The most
// expensive soft term: a day of meetings with no gaps is the
// thing attendees complain about. Raw cost (global) = the number of meeting
// pairs where one ends at the grain the other starts; 0 = every meeting is
// followed by a break.
struct ConsecutiveMeetingsCost final : GrainOccupancyConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ConsecutiveMeetingsCost(double weight = kDefaultWeight)
        : GrainOccupancyConstraint("consecutiveMeetingsCost", weight, kDefaultLevel) {}

protected:
    const std::int64_t& total(const GrainOccupancy& grains) const override {
        return grains.backToBack();
    }
    std::int64_t total(const GrainOccupancy::Totals& totals) const override {
        return totals.backToBack;
    }
};

}  // namespace ms

#endif  // MS_SCORE_CONSTRAINT_CONSECUTIVE_MEETINGS_COST_HPP
