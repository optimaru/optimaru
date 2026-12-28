#ifndef FCS_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
#define FCS_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP

#include "fcs/score/constraint/common.hpp"

namespace fcs {

// Assignments whose employee lacks the skill the seat requires. Per employee: the number of such
// assignments. A seat with an empty required skill never counts.
struct RequiredSkillCost final : PerAssignmentConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredSkillCost(double weight = kDefaultWeight)
        : PerAssignmentConstraint("requiredSkillCost", weight, kDefaultLevel) {}
    bool violated(const FlightCrewSchedule& schedule, int assignmentIndex,
                  int employeeIndex) const override {
        return ScoreCalculator::missingRequiredSkill(schedule, assignmentIndex, employeeIndex);
    }
};

}  // namespace fcs

#endif  // FCS_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
