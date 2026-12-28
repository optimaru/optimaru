#ifndef QAP_SCORE_CONSTRAINT_COMMON_HPP
#define QAP_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "qap/model/domain.hpp"
#include "qap/score/calculation/score_calculator.hpp"

namespace qap {

// What the five constraints share. A unit is a location and its members are the facilities there,
// exactly one in a bijection. The three side constraints have one cost per location, which the
// exponent shapes and hard rounds. The two objectives are globals with one total, updated as
// facilities join and leave.
//
// An unassigned facility (-1) adds nothing, but a location fixed to it counts 1. Every component
// needs ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<QuadraticAssignmentProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<QuadraticAssignmentProblem>;
using QapUnitConstraint = optimaru::UnitConstraint<QuadraticAssignmentProblem>;

namespace detail {

inline void requirePrepared(const QuadraticAssignmentProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error("qap constraints require ScoreCalculator::prepare(problem) first");
    }
}

// Whether the matrix holds a negative entry, so that an objective's total can be negative. Works
// before prepare().
inline bool hasNegative(const std::vector<std::vector<std::int64_t>>& matrix) {
    for (const auto& row : matrix) {
        for (std::int64_t value : row) {
            if (value < 0) return true;
        }
    }
    return false;
}

inline bool hasNegative(const std::optional<std::vector<std::vector<std::int64_t>>>& matrix) {
    return matrix.has_value() && hasNegative(*matrix);
}

}  // namespace detail

// Base of the two globals.
using QapMemberChangeGlobalConstraint =
        optimaru::MemberChangeGlobalConstraint<QuadraticAssignmentProblem>;

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_COMMON_HPP
