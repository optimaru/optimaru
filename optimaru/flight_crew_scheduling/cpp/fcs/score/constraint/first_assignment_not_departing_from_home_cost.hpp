#ifndef FCS_SCORE_CONSTRAINT_FIRST_ASSIGNMENT_NOT_DEPARTING_FROM_HOME_COST_HPP
#define FCS_SCORE_CONSTRAINT_FIRST_ASSIGNMENT_NOT_DEPARTING_FROM_HOME_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// First assignments that do not leave from the home airport. Per employee: the assignments at their
// earliest departure time (ties all count) that leave from another airport; 0 without assignments.
struct FirstAssignmentNotDepartingFromHomeCost final : ItineraryConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit FirstAssignmentNotDepartingFromHomeCost(double weight = kDefaultWeight)
        : ItineraryConstraint("firstAssignmentNotDepartingFromHomeCost", weight, kDefaultLevel,
                              &ItineraryStats::firstNotHome) {}
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_FIRST_ASSIGNMENT_NOT_DEPARTING_FROM_HOME_COST_HPP
