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

// Bases of the four constraints. A unit is a team and its members are the assignments it has; an
// unassigned one (team == -1) is in no unit and costs nothing. The two hard constraints are per
// team and read the shared TeamDays. The two imbalances are statistics over all teams or pairs, so
// they are globals.
//
// The weight of a medium constraint is in medium units: the calculator applies the 1e6 of
// kMediumFold. Both imbalances use optimaru::unfairness_from_aggregates, so an assembly gives the
// same double as the full recompute.

using DecomposedCalculator = optimaru::DecomposedObjective<TournamentSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<TournamentSchedule>;
using TsUnitConstraint = optimaru::UnitConstraint<TournamentSchedule>;

// A component's kDefaultWeight as an integer, for the full recompute in int64. Fails to compile
// when a default weight is not integral or the component is on another level.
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

// Assignments per (team, day), unavailability facts per (team, day), the load of each team and the
// number of loaded teams. The two hard constraints and the guided moves share it. It follows joins
// and leaves before the constraints do, so a delta is one lookup. Unassigned assignments count
// nowhere.
class TeamDays final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "ts.team_days";

    // Built once per calculator reset, from the current teams.
    void reset_once(const TournamentSchedule& schedule) {
        if (!claim_reset()) return;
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
    // A join first takes the assignment out of the team it is counted in, and a leave counts only
    // while it is counted there, so a move's join and leave may arrive in either order.
    void on_member_changed(int team, int assignment, bool joined) override {
        const int counted = teamOf_[static_cast<std::size_t>(assignment)];
        if (!joined) {
            if (counted == team) count(team, assignment, -1);
            return;
        }
        if (counted >= 0) count(counted, assignment, -1);
        count(team, assignment, +1);
    }

    // The other assignments `team` has on `assignment`'s day.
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

// A unit constraint that reads TeamDays.
struct TeamDaysConstraint : TsUnitConstraint {
    using TsUnitConstraint::TsUnitConstraint;

    void on_reset(const TournamentSchedule& schedule) override { days_->reset_once(schedule); }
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

using MemberChangeGlobalConstraint = optimaru::MemberChangeGlobalConstraint<TournamentSchedule>;

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_COMMON_HPP
