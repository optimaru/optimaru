#ifndef FCS_CONSTRAINTS_HPP
#define FCS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "fcs/score/constraint/common.hpp"
#include "fcs/score/constraint/employee_unavailability_cost.hpp"
#include "fcs/score/constraint/first_assignment_not_departing_from_home_cost.hpp"
#include "fcs/score/constraint/flight_conflict_cost.hpp"
#include "fcs/score/constraint/last_assignment_not_arriving_at_home_cost.hpp"
#include "fcs/score/constraint/required_skill_cost.hpp"
#include "fcs/score/constraint/transfer_between_two_flights_cost.hpp"

namespace fcs {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("employeeUnavailabilityCost", 2)
//         .soft("transferBetweenTwoFlightsCost")
//         .drop("firstAssignmentNotDepartingFromHomeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<RequiredSkillCost>();
    assembly.emplace<FlightConflictCost>();
    assembly.emplace<TransferBetweenTwoFlightsCost>();
    assembly.emplace<EmployeeUnavailabilityCost>();
    assembly.emplace<FirstAssignmentNotDepartingFromHomeCost>();
    assembly.emplace<LastAssignmentNotArrivingAtHomeCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace fcs

#endif  // FCS_CONSTRAINTS_HPP
