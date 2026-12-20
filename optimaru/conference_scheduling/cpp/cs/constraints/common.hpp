#ifndef CS_CONSTRAINTS_COMMON_HPP
#define CS_CONSTRAINTS_COMMON_HPP

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include "cs/model/domain.hpp"
#include "cs/score/score_calculator.hpp"
#include "cs/score/tallies.hpp"
#include "optimaru/score/constraint_assembly.hpp"
#include "optimaru/score/decomposed_objective.hpp"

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
// assembly by name in optimaru/score/constraint_assembly.hpp; kDefaultWeight /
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

// The shared projection: the tallies of every constraint, kept up from the
// joins and leaves the context hears itself, rebuilt once per calculator
// reset.
struct BreakdownProjection final : optimaru::SharedConstraintContext {
    void resetOnce(const ConferenceSchedule& schedule) {
        if (resetGeneration_ == generation) return;
        resetGeneration_ = generation;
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

private:
    ConferenceTallies tallies_;
    std::uint64_t resetGeneration_ = ~std::uint64_t{0};
};

// ---------------------------------------------------------------------------
// Breakdown-projection constraints
// ---------------------------------------------------------------------------
// Shared base of all 37 components: the subclass writes `select` only — which
// term of the breakdown it owns — and everything else (the shared projection,
// the level and the weight) comes from here.
struct BreakdownConstraint : CsGlobalConstraint {
    using CsGlobalConstraint::CsGlobalConstraint;
    // Not copyable: a copy would share the bound projection, whose tallies
    // only the calculator that built it may move.
    BreakdownConstraint(const BreakdownConstraint&) = delete;
    BreakdownConstraint& operator=(const BreakdownConstraint&) = delete;

    // This constraint's raw penalty units out of one breakdown. Reward constraints
    // return a NEGATIVE value (see the sign convention above).
    virtual std::int64_t select(const Breakdown& breakdown) const = 0;

    const char* shared_context_key() const override { return "cs.breakdown"; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<BreakdownProjection>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        projection_ = static_cast<BreakdownProjection*>(&context);
    }
    bool notified_through_context() const override { return true; }

    void reset(const ConferenceSchedule& schedule,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        if (!schedule.prepared) {
            throw std::logic_error(
                    "cs constraints require "
                    "ScoreCalculator::prepare(schedule) first");
        }
        projection_->resetOnce(schedule);
    }
    // Unreachable: the projection hears the changes (notified_through_context).
    void on_unit_changed(const ConferenceSchedule& /*schedule*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {
        throw std::logic_error(name +
                               ": on_unit_changed is unreachable (the projection hears changes)");
    }
    double cost() const override { return static_cast<double>(select(projection_->breakdown())); }

private:
    BreakdownProjection* projection_ = nullptr;
};

}  // namespace cs

#endif  // CS_CONSTRAINTS_COMMON_HPP
