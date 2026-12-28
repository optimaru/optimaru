#ifndef ES_SCORE_CONSTRAINT_ASSIGNMENT_CONSTRAINT_HPP
#define ES_SCORE_CONSTRAINT_ASSIGNMENT_CONSTRAINT_HPP

#include "es/score/constraint/common.hpp"

namespace es {

struct EmployeeAssignmentDeltaGroup;

// Base of the constraints whose delta comes from one shift joining or leaving an employee. The
// calculator evaluates all of them that are present as one group.
struct GroupableAssignmentConstraint : EsUnitConstraint {
    using EsUnitConstraint::EsUnitConstraint;
    const char* delta_group_key() const override;
    std::unique_ptr<optimaru::UnitConstraintDeltaGroup<EmployeeSchedule>> create_delta_group()
            const override;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_ASSIGNMENT_CONSTRAINT_HPP
