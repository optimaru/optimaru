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

// The base of the constraint components. Most conference constraints relate pairs of talks, so each
// component reads one term of a shared Breakdown instead of computing its own: BreakdownProjection
// holds ConferenceTallies, which follows every move in O(timeslots x tags of the talk). A component
// names its Breakdown member and adds a weight and a level.
//
// A positive cost is a penalty; the three *DiversityCost rewards are negative.
// ScoreCalculator::prepare must have run.

using DecomposedCalculator = optimaru::DecomposedObjective<ConferenceSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ConferenceSchedule>;
using CsUnitConstraint = optimaru::UnitConstraint<ConferenceSchedule>;
using CsGlobalConstraint = optimaru::GlobalConstraint<ConferenceSchedule>;

// A component's kDefaultWeight as an integer, for the full recompute in int64. Fails to compile
// when a default weight is not integral or the component is on another level.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t monolithicWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the monolithic calculators sum this constraint into "
                  "another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the monolithic calculators assume integral default "
                  "weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = monolithicWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kSoftWeight = monolithicWeight<Component, optimaru::Level::Soft>();

namespace detail {

inline void requirePrepared(const ConferenceSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "cs constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

// The tallies of every constraint, updated at every join and leave and rebuilt once per calculator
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

// The base of all components: cost = sign * breakdown.*term.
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
