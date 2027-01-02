#ifndef CS_SCORE_CONSTRAINT_COMMON_HPP
#define CS_SCORE_CONSTRAINT_COMMON_HPP

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/score/calculation/tallies.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace cs {

// What the constraint components share. Most conference constraints relate pairs of talks, so they
// read one term of a shared Breakdown instead of computing their own: BreakdownProjection holds
// ConferenceTallies, which follows every move in O(timeslots x tags of the talk). Such a component
// (BreakdownConstraint) names its Breakdown member and adds a weight and a level. One that reads
// only the talks of a cell can be a CsUnitConstraint with a cost of its own.
//
// A positive cost is a penalty; the *DiversityCost rewards are negative.
// ScoreCalculator::prepare must have run.

using DecomposedCalculator = optimaru::DecomposedObjective<ConferenceSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ConferenceSchedule>;
using CsUnitConstraint = optimaru::UnitConstraint<ConferenceSchedule>;
using CsGlobalConstraint = optimaru::GlobalConstraint<ConferenceSchedule>;

namespace detail {

inline void requirePrepared(const ConferenceSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "cs constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

// The shared tallies, updated at every join and leave and rebuilt once per calculator
// reset.
struct BreakdownProjection final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "cs.breakdown";

    void reset_once(const ConferenceSchedule& schedule) {
        detail::requirePrepared(schedule);
        if (!claim_reset()) return;
        tallies_.reset(schedule);
    }
    bool hears_member_changes() const override { return true; }
    // A leave counts only while the talk still holds that value, so a move's join and leave may
    // arrive in either order.
    void on_member_changed(int slotRoom, int talk, bool joined) override {
        if (joined) {
            tallies_.insert(talk, slotRoom);
        } else if (tallies_.valueOf(talk) == slotRoom) {
            tallies_.retract(talk);
        }
    }
    const Breakdown& breakdown() const { return tallies_.breakdown(); }
    bool isHotTalk(int talk) const { return tallies_.isHotTalk(talk); }

private:
    ConferenceTallies tallies_;
};

// The base of the components that read the tallies: cost = sign * breakdown.*term.
struct BreakdownConstraint
    : optimaru::ContextGlobalConstraint<ConferenceSchedule, BreakdownProjection> {
    using Term = std::int64_t Breakdown::*;

    // `sign` is -1 for a reward. The score reads the member directly (raw_source) instead of
    // calling cost().
    BreakdownConstraint(std::string constraint_name, double constraintWeight,
                        optimaru::Level constraintLevel, Term term, std::int64_t sign = 1)
        : ContextGlobalConstraint(std::move(constraint_name), constraintWeight, constraintLevel),
          term_(term),
          sign_(sign) {
        if (term_ == nullptr) throw std::logic_error(name + ": names no Breakdown member");
    }

    double cost() const override {
        return static_cast<double>(sign_ * (context().breakdown().*term_));
    }
    RawSource raw_source() const override { return {&(context().breakdown().*term_), sign_}; }

private:
    Term term_;
    std::int64_t sign_;
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_COMMON_HPP
