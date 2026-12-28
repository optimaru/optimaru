#ifndef MS_SCORE_CONSTRAINT_CONSECUTIVE_MEETINGS_COST_HPP
#define MS_SCORE_CONSTRAINT_CONSECUTIVE_MEETINGS_COST_HPP

#include "ms/score/constraint/common.hpp"

namespace ms {

// Meetings without a free grain between them, whatever their rooms and attendees. Raw cost = the
// pairs where one ends at the grain the other starts.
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
