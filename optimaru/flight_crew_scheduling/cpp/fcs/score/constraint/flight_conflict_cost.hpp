#ifndef FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP
#define FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Hard, weight 10: flightConflictCost — one point per pair of the same
// employee's assignments whose flights overlap in time (aStart < bEnd &&
// bStart < aEnd; touching flights do not overlap). Raw cost per employee =
// the number of such pairs in their itinerary, so 0 = nobody is booked on two
// flights at once.
struct FlightConflictCost final : ItineraryConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit FlightConflictCost(double weight = kDefaultWeight)
        : ItineraryConstraint("flightConflictCost", weight, kDefaultLevel,
                              &ItineraryStats::conflictPairs) {}
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP
