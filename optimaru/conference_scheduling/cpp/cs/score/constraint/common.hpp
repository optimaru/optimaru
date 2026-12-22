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

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The 37 conference-scheduling constraints (17 hard + 20 soft), one small
// component each on the engine's DecomposedObjective, next to
// ConferenceSchedulingIncrementalScoreCalculator, which folds the same
// tallies at the default weights.
//
// Decomposition strategy: BY PROJECTION, not by re-derivation.
// -------------------------------------------------------------------------
// Most of these 37 constraints relate talks PAIRWISE — same room, same speaker,
// overlapping timeslots, shared tags, prerequisite chains, same-day grouping,
// per-speaker makespans — so almost none of them decomposes per decision
// value, and the pair semantics (which of `overlap`, `combined duration`,
// `prevailing tags` a constraint weighs, and over which join) are intricate enough
// that re-deriving each one independently would be 37 chances to drift from
// the reference.
//
// So every component here is a thin PROJECTION of one term out of
// ScoreCalculator::Breakdown — the very structure the full recompute produces.
// The components share ONE BreakdownProjection (the engine's shared-context
// contract): ConferenceTallies, which hears every join and leave itself
// (hears_member_changes) and keeps each term up from them, in
// O(timeslots x tags) per change rather than a full O(talks^2) recompute. A
// component selects its own field and applies its own weight and level, and
// is sent no change itself (notified_through_context).
//
// What that buys, which the default-weight calculator cannot offer:
//   - assemble any SUBSET of the 37 constraints;
//   - re-weight or re-level any of them per instance;
//   - read exact per-constraint totals through constraint_totals().
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/extending.md. The monolithic calculators read the same
// kDefaultWeight constants, so the default assembly scores bit-for-bit like
// ScoreCalculator::score. Each Breakdown member carries its component's
// registry name. The three *DiversityCost constraints are rewards: they return
// negative costs and are marked `reward = true; level_flippable = false;`, so
// hard() and any level change are refused.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (the solve() overload and the monolithic path both call it).

using DecomposedCalculator = optimaru::DecomposedObjective<ConferenceSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<ConferenceSchedule>;
using CsUnitConstraint = optimaru::UnitConstraint<ConferenceSchedule>;
using CsGlobalConstraint = optimaru::GlobalConstraint<ConferenceSchedule>;

// A component's kDefaultWeight as an exact integer, for the monolithic
// calculators (Breakdown's weighted totals and the incremental calculator),
// which are the default assembly computed exactly, in
// int64. Fails to compile if a default weight stops being integral or if
// a component leaves the level the monolith sums it into.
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

// The shared projection: the tallies of every constraint, kept up from the
// joins and leaves the context hears itself, rebuilt once per calculator
// reset.
struct BreakdownProjection final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "cs.breakdown";

    void resetOnce(const ConferenceSchedule& schedule) {
        detail::requirePrepared(schedule);
        if (!claimReset()) return;
        tallies_.reset(schedule);
    }
    bool hears_member_changes() const override { return true; }
    // A leave counts only while the talk still holds that value, so the
    // order in which a move's join and leave arrive does not matter.
    void on_member_changed(int slotRoom, int talk, bool joined) override {
        if (joined) {
            tallies_.insert(talk, slotRoom);
        } else if (tallies_.valueOf(talk) == slotRoom) {
            tallies_.retract(talk);
        }
    }
    const Breakdown& breakdown() const { return tallies_.breakdown(); }
    // ConferenceTallies::isHotTalk: the solver's selection bias.
    bool isHotTalk(int talk) const { return tallies_.isHotTalk(talk); }

private:
    ConferenceTallies tallies_;
};

// ---------------------------------------------------------------------------
// Breakdown-projection constraints
// ---------------------------------------------------------------------------
// Shared base of all 37 components: the subclass names the member of the
// breakdown it owns (with -1 for a reward), or writes `select` for a term that
// is not one member; everything else (the shared projection, the level and
// the weight) comes from here.
struct BreakdownConstraint
    : optimaru::ContextGlobalConstraint<ConferenceSchedule, BreakdownProjection> {
    using Term = std::int64_t Breakdown::*;

    // A component that overrides select().
    using ContextGlobalConstraint::ContextGlobalConstraint;
    // A component whose raw cost is sign * breakdown.*term. The tallies keep
    // that member current at every join and leave, so the score reads it
    // directly (raw_source) instead of calling cost().
    BreakdownConstraint(std::string constraint_name, double constraintWeight,
                        optimaru::Level constraintLevel, Term term, std::int64_t sign = 1)
        : ContextGlobalConstraint(std::move(constraint_name), constraintWeight, constraintLevel),
          term_(term),
          sign_(sign) {}

    // This constraint's raw penalty units out of one breakdown. Reward constraints
    // return a NEGATIVE value (see the sign convention above).
    virtual std::int64_t select(const Breakdown& breakdown) const {
        if (term_ == nullptr) throw std::logic_error(name + ": names no term and has no select()");
        return sign_ * (breakdown.*term_);
    }

    double cost() const override { return static_cast<double>(select(context().breakdown())); }
    RawSource raw_source() const override {
        if (term_ == nullptr) return {};
        return {&(context().breakdown().*term_), sign_};
    }

private:
    Term term_ = nullptr;
    std::int64_t sign_ = 1;
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_COMMON_HPP
