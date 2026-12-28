#ifndef MC_SCORE_CONSTRAINT_COMMON_HPP
#define MC_SCORE_CONSTRAINT_COMMON_HPP

#include <stdexcept>
#include <vector>

#include "mc/model/domain.hpp"
#include "mc/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace mc {

// What the six constraints share. A unit is a side and its members are the vertices on it; an
// unassigned vertex is in neither. Four constraints have one cost per side, which the exponent
// shapes and hard rounds. The imbalance and the cut are globals with one total, updated as vertices
// join and leave.
//
// The deltas of the pair constraints read the partner's side from the solution. That is exact,
// because the engine reports changes one vertex at a time. Every component needs
// ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<MaxCutProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<MaxCutProblem>;
using McUnitConstraint = optimaru::UnitConstraint<MaxCutProblem>;

namespace detail {

inline void requirePrepared(const MaxCutProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "mc constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

// Per vertex: 1 when it is a member of the unit. O(V), but cost() runs only at a reset and in
// tests.
inline std::vector<char> memberFlags(const MaxCutProblem& problem,
                                     const std::vector<int>& members) {
    std::vector<char> in(problem.vertexIds.size(), 0);
    for (int v : members) in[v] = 1;
    return in;
}

// Base of the two globals.
using MemberChangeConstraint = optimaru::MemberChangeGlobalConstraint<MaxCutProblem>;

}  // namespace detail

}  // namespace mc

#endif  // MC_SCORE_CONSTRAINT_COMMON_HPP
