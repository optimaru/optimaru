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

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The three facility-location constraints, one small component each on
// the engine's DecomposedObjective, which every solve searches on. All three
// are exact O(1) deltas and answer change and batch previews,
// so the engine prices a consumer's new facility without making the change.
//
// Unit choice: the assignment shape's unit is the VALUE, i.e. one facility;
// members are the consumers currently assigned to it. Every constraint is a
// function of one facility and its consumers, so all three decompose per
// unit and none of them needs a GlobalConstraint. "Facility serves at least
// one consumer" — the condition gating both the capacity and the setup-cost
// term — is `!members.empty()` here.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. The full recompute reads the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score.
//
// Every component requires ScoreCalculator::prepare(problem) to have run
// (every solve and constraint_costs() call it).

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

// The demand every facility carries.
class FacilityLoads final : public optimaru::UnitLoads {
public:
    static constexpr const char* kKey = "fl.loads";

    void resetOnce(const FacilityLocationProblem& problem) {
        if (!claimReset()) return;
        detail::requirePrepared(problem);
        reset(
                problem.facilityCount(), problem.consumerCount(),
                [&](int consumer) { return problem.consumers[consumer].demand; },
                [&](int consumer) { return problem.consumers[consumer].facility; });
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_COMMON_HPP
