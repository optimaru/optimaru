#ifndef FL_SCORE_CONSTRAINT_COMMON_HPP
#define FL_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <stdexcept>
#include <vector>

#include "fl/model/domain.hpp"
#include "fl/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/unit_loads.hpp"

namespace fl {

// What the constraints share. A unit is a facility and its members are the consumers assigned
// to it; a facility is in use when it has members. The default ones have an exact O(1) delta and
// answer previews, so the engine prices a change without making it. Every component needs
// ScoreCalculator::prepare(problem) to have run.

using DecomposedCalculator = optimaru::DecomposedObjective<FacilityLocationProblem>;
using ConstraintAssembly = optimaru::ConstraintAssembly<FacilityLocationProblem>;
using FlUnitConstraint = optimaru::UnitConstraint<FacilityLocationProblem>;
using FlGlobalConstraint = optimaru::GlobalConstraint<FacilityLocationProblem>;

namespace detail {

inline void requirePrepared(const FacilityLocationProblem& problem) {
    if (!problem.prepared) {
        throw std::logic_error(
                "fl constraints require "
                "ScoreCalculator::prepare(problem) first");
    }
}

}  // namespace detail

// The demand on every facility.
class FacilityLoads final : public optimaru::UnitLoads {
public:
    static constexpr const char* kKey = "fl.loads";

    void reset_once(const FacilityLocationProblem& problem) {
        if (!claim_reset()) return;
        detail::requirePrepared(problem);
        reset(
                problem.facilityCount(), problem.consumerCount(),
                [&](int consumer) { return problem.consumers[consumer].demand; },
                [&](int consumer) { return problem.consumers[consumer].facility; });
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_COMMON_HPP
