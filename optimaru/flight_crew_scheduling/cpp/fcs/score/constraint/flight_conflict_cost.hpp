#ifndef FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP
#define FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Pairs of the same employee's flights that overlap (aStart < bEnd && bStart < aEnd; touching
// flights do not). Per employee: the number of pairs.
struct FlightConflictCost final : ItineraryConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit FlightConflictCost(double weight = kDefaultWeight)
        : ItineraryConstraint("flightConflictCost", weight, kDefaultLevel,
                              &ItineraryStats::conflictPairs) {}
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_FLIGHT_CONFLICT_COST_HPP
