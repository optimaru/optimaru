#ifndef BP_SCORE_CONSTRAINT_COMMON_HPP
#define BP_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "bp/model/domain.hpp"
#include "bp/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace bp {

// Bases of the five constraints. A unit is a bin and its members are the items in it. usedBinsCost
// is a global with one total, so that its exponent shapes the number of bins. Every component needs
// ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<BinPackingProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<BinPackingProblem>;
using BpUnitConstraint = optimaru::UnitConstraint<BinPackingProblem>;
using BpGlobalConstraint = optimaru::GlobalConstraint<BinPackingProblem>;

namespace detail {

inline void requirePrepared(const BinPackingProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "bp constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

}  // namespace detail

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_COMMON_HPP
