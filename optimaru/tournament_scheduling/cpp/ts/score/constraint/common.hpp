#ifndef TS_SCORE_CONSTRAINT_COMMON_HPP
#define TS_SCORE_CONSTRAINT_COMMON_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "ts/model/domain.hpp"
#include "ts/score/calculation/score_calculator.hpp"

namespace ts {

// ---------------------------------------------------------------------------
// Constraint components
// ---------------------------------------------------------------------------
// The four constraints of this use case, one small component each on the
// engine's DecomposedObjective. Every solve scores with an assembly of them;
// ScoreCalculator (score/calculation/score_calculator.hpp) stays as the full
// recompute and the final score of the default solve.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one team; members are the assignments currently given to it.
// Unassigned assignments (team == -1) belong to no unit and so contribute
// nothing, exactly like in the full recompute.
//
// The two hard rules are per-team sums and run as UnitConstraints over the
// shared TeamDays counts. Both load-balance rules are statistics ACROSS units —
// an unfairness over the per-team loads, and one over the per-team-PAIR
// confrontation counts — so they run as GlobalConstraints kept up from the
// joins and leaves.
//
// Names and defaults: every component is one `<Subject>Cost` struct in
// score/constraint/<subject>_cost.hpp whose registry name is the struct name with a
// lower-case first letter ("teamConflictCost"; Python sees it as
// team_conflict_cost). Its default level and weight are declared ONCE, as
// `kDefaultLevel` / `kDefaultWeight`; the constructor takes the weight first
// and defaults it to kDefaultWeight. constraint_info() and the CP-SAT
// reference read them from there, and the full recompute reads the same
// constants (score_calculator.cpp).
//
//   teamConflictCost                 hard,   1  same-day assignment pairs
//   teamUnavailabilityCost           hard,   1  violated unavailability facts
//   assignmentCountImbalanceCost     medium, 1  unfairness of per-team counts
//   confrontationCountImbalanceCost  soft,   1  unfairness of per-pair counts
//
// Score levels: this use case scores on hard / medium / soft levels. This
// domain keeps the engine's Score and declares how its medium level
// folds into soft ONCE, in domain.hpp (kMediumFold = into_soft(kMediumScale =
// 1e6), registered through optimaru::MediumFoldOf<TournamentSchedule>). The
// medium component is `Level::Medium` at weight 1 in medium units; the
// decomposed calculator keeps a separate medium accumulator and folds it with
// that constant. Both unfairness values go through
// optimaru::unfairnessFromAggregates, so an assembly of all four
// reproduces the full recompute's double bit-for-bit.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md.
//
// The level and the weight of each component are DEFAULTS — assembly-time
// metadata, not part of the cost. Override them per instance through the
// assembly's knob setters (`weight` / `level` / `exponent` / `offset` /
// `clip`; `hard` / `soft` are level(Hard) / level(Soft)) or the validated
// `set_weight` / `set_level` / `set_exponent` / `set_offset` / `set_clip` of the
// component (`component->set_level(optimaru::Level::Soft)`). Any component may
// take any of the three levels: the medium component moved to hard costs 1
// hard per raw unit (rounded), moved to soft 1 soft per raw unit (outside
// the fold), a hard or soft one moved to medium 1 medium unit; an explicit
// weight is in units of the level in effect. A name may be held several
// times (ConstraintAssembly::add_instances), each instance with its own knobs.

using DecomposedCalculator = optimaru::DecomposedObjective<TournamentSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<TournamentSchedule>;
using TsUnitConstraint = optimaru::UnitConstraint<TournamentSchedule>;

// A component's kDefaultWeight as an exact integer, for the full recompute
// (score_calculator.cpp), which is the default assembly computed by hand.
// Fails to compile if a default weight stops being integral or if a component
// leaves the level the full recompute sums it into.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t fullRecomputeWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the full recompute sums this constraint into "
                  "another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the full recompute assumes integral default "
                  "weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = fullRecomputeWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kMediumWeight = fullRecomputeWeight<Component, optimaru::Level::Medium>();
template <typename Component>
constexpr std::int64_t kSoftWeight = fullRecomputeWeight<Component, optimaru::Level::Soft>();

namespace detail {

inline int dayOf(const TournamentSchedule& schedule, int assignmentIndex) {
    return schedule.teamAssignments[assignmentIndex].day;
}

}  // namespace detail

// ---------------------------------------------------------------------------
// Assignments per (team, day)
// ---------------------------------------------------------------------------
// The shared context of the two hard constraints: how many assignments each
// team holds on each day, the unavailability facts per (team, day), each
// team's load and how many teams hold at least one assignment. It hears every
// join and leave itself, before the constraints, so their deltas are one
// lookup instead of a walk over the team's assignments; the solver's guided
// moves read the same counts. An unassigned assignment (team -1) counts
// nowhere.
class TeamDays final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ts.team_days";

    // Rebuilt once per calculator reset, from the assignments' current teams.
    void resetOnce(const TournamentSchedule& schedule) {
        if (!claimReset()) return;
        schedule_ = &schedule;
        teamCount_ = schedule.teamCount();
        dayCount_ = schedule.dayCount();
        cells_.assign(static_cast<std::size_t>(teamCount_) * dayCount_, 0);
        penalties_.assign(cells_.size(), 0);
        for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
            if (penalty.team >= 0 && penalty.team < teamCount_ && penalty.day >= 0 &&
                penalty.day < dayCount_)
                ++penalties_[cellOffset(penalty.team, penalty.day)];
        }
        teamLoad_.assign(static_cast<std::size_t>(teamCount_), 0);
        loaded_ = 0;
        teamOf_.assign(schedule.teamAssignments.size(), -1);
        for (int a = 0; a < static_cast<int>(schedule.teamAssignments.size()); ++a) {
            const int team = schedule.teamAssignments[static_cast<std::size_t>(a)].team;
            if (team >= 0) count(team, a, +1);
        }
    }
    bool hears_member_changes() const override { return true; }
    // A join first takes the assignment out of the team it is counted in, and
    // a leave counts only while it is counted in that team, so the order in
    // which a move's join and leave arrive does not matter.
    void on_member_changed(int team, int assignment, bool joined) override {
        const int counted = teamOf_[static_cast<std::size_t>(assignment)];
        if (!joined) {
            if (counted == team) count(team, assignment, -1);
            return;
        }
        if (counted >= 0) count(counted, assignment, -1);
        count(team, assignment, +1);
    }

    // The OTHER assignments `team` holds on `assignment`'s day.
    int othersOnDay(int team, int assignment) const {
        const int day = detail::dayOf(*schedule_, assignment);
        const int here = cells_[cellOffset(team, day)];
        return teamOf_[static_cast<std::size_t>(assignment)] == team ? here - 1 : here;
    }
    int cellCount(int team, int day) const { return cells_[cellOffset(team, day)]; }
    int penaltyCount(int team, int day) const { return penalties_[cellOffset(team, day)]; }
    const std::vector<std::int64_t>& teamLoads() const { return teamLoad_; }
    int loadedTeamCount() const { return loaded_; }

private:
    std::size_t cellOffset(int team, int day) const {
        return static_cast<std::size_t>(team) * static_cast<std::size_t>(dayCount_) +
               static_cast<std::size_t>(day);
    }
    void count(int team, int assignment, int sign) {
        teamOf_[static_cast<std::size_t>(assignment)] = sign > 0 ? team : -1;
        cells_[cellOffset(team, detail::dayOf(*schedule_, assignment))] += sign;
        std::int64_t& load = teamLoad_[static_cast<std::size_t>(team)];
        if (sign > 0 && load++ == 0) ++loaded_;
        if (sign < 0 && --load == 0) --loaded_;
    }

    const TournamentSchedule* schedule_ = nullptr;
    int teamCount_ = 0;
    int dayCount_ = 0;
    std::vector<int> cells_;      // (team, day) -> assignments counted there
    std::vector<int> penalties_;  // (team, day) -> unavailability facts
    std::vector<std::int64_t> teamLoad_;
    int loaded_ = 0;           // teams with at least one assignment
    std::vector<int> teamOf_;  // per assignment, the team it is counted in, or -1
};

// A unit constraint that reads TeamDays (bound under its key, reset once).
struct TeamDaysConstraint : TsUnitConstraint {
    using TsUnitConstraint::TsUnitConstraint;

    void on_reset(const TournamentSchedule& schedule) override { days_->resetOnce(schedule); }
    const char* shared_context_key() const override { return TeamDays::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<TeamDays>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        days_ = &optimaru::shared_context_as<TeamDays>(context);
    }

protected:
    const TeamDays& days() const { return *days_; }

private:
    TeamDays* days_ = nullptr;
};

// ---------------------------------------------------------------------------
// Cross-unit global constraints
// ---------------------------------------------------------------------------
// Shared base: the aggregates are kept from joins and leaves alone.
using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<TournamentSchedule>;

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_COMMON_HPP
