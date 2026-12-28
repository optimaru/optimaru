#ifndef FCS_SCORE_CONSTRAINT_LAST_ASSIGNMENT_NOT_ARRIVING_AT_HOME_COST_HPP
#define FCS_SCORE_CONSTRAINT_LAST_ASSIGNMENT_NOT_ARRIVING_AT_HOME_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Last assignments that do not land at the home airport. Per employee: the assignments at their
// latest departure time (ties all count) that arrive elsewhere; 0 without assignments.
struct LastAssignmentNotArrivingAtHomeCost final : ItineraryConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LastAssignmentNotArrivingAtHomeCost(double weight = kDefaultWeight)
        : ItineraryConstraint("lastAssignmentNotArrivingAtHomeCost", weight, kDefaultLevel,
                              &ItineraryStats::lastNotHome) {}
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_LAST_ASSIGNMENT_NOT_ARRIVING_AT_HOME_COST_HPP
