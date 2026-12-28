#ifndef FCS_SCORE_CONSTRAINT_EMPLOYEE_UNAVAILABILITY_COST_HPP
#define FCS_SCORE_CONSTRAINT_EMPLOYEE_UNAVAILABILITY_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Assignments on a day the employee is unavailable, departure to arrival date inclusive. Per
// employee: the number of such assignments.
struct EmployeeUnavailabilityCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit EmployeeUnavailabilityCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("employeeUnavailabilityCost", weight, kDefaultLevel) {}
    bool violated(const FlightCrewSchedule& schedule, int assignmentIndex,
                  int employeeIndex) const override {
        return ScoreCalculator::unavailableEmployee(schedule, assignmentIndex, employeeIndex);
    }
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_EMPLOYEE_UNAVAILABILITY_COST_HPP
