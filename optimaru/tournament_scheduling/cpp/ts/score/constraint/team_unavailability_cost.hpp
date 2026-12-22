#ifndef TS_SCORE_CONSTRAINT_TEAM_UNAVAILABILITY_COST_HPP
#define TS_SCORE_CONSTRAINT_TEAM_UNAVAILABILITY_COST_HPP

#include "ts/score/constraint/common.hpp"

namespace ts {

// Hard, weight 1: teamUnavailabilityCost — a team playing on a day it is
// unavailable. Raw cost per team = the number of its UnavailabilityPenalty
// FACTS whose (team, day) cell holds at least one assignment, so 0 = the team
// plays on none of its unavailable days. Per fact, not per assignment: two
// facts for the same cell cost two, one fact over a cell with three
// assignments still costs one.
//
// That "at least one" is a clamp, but the shared TeamDays counts the team's
// assignments per day, so the delta is exact in O(1): an assignment moves the
// cost only when it is the team's first (or last) on its day. It only ever
// applies to teams that actually carry a fact, and declares exactly that
// scope, so the calculator skips it on every other team.
struct TeamUnavailabilityCost final : TeamDaysConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeamUnavailabilityCost(double weight = kDefaultWeight)
        : TeamDaysConstraint("teamUnavailabilityCost", weight, kDefaultLevel) {}
    void on_reset(const TournamentSchedule& schedule) override {
        TeamDaysConstraint::on_reset(schedule);
        // Per team: the days it is unavailable on, WITH duplicates — one
        // entry per fact, which is what the per-fact count means.
        daysByTeam_.assign(schedule.teamCount(), {});
        for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
            // The same filter as TeamDays::resetOnce, so the cost and the delta
            // count the same facts.
            if (penalty.team >= 0 && penalty.team < schedule.teamCount() && penalty.day >= 0 &&
                penalty.day < schedule.dayCount())
                daysByTeam_[penalty.team].push_back(penalty.day);
        }
        scoped_.clear();
        for (int team = 0; team < schedule.teamCount(); ++team) {
            if (!daysByTeam_[team].empty()) scoped_.push_back(team);
        }
        occupied_.assign(schedule.dayCount(), 0);
    }
    const std::vector<int>* scoped_units() const override { return &scoped_; }
    double cost(const TournamentSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        const std::vector<int>& days = daysByTeam_[unit];
        if (days.empty()) return 0.0;
        for (int assignment : members) occupied_[detail::dayOf(schedule, assignment)] = 1;
        std::int64_t hits = 0;
        for (int day : days) hits += occupied_[day];
        for (int assignment : members) occupied_[detail::dayOf(schedule, assignment)] = 0;
        return static_cast<double>(hits);
    }
    // An assignment changes the hits only when it is the team's first (or
    // last) on its day: then the day's facts count (or stop counting).
    bool supports_delta() const override { return true; }
    double delta_cost(const TournamentSchedule& schedule, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        if (days().othersOnDay(unit, entity) != 0) return 0.0;
        return static_cast<double>(days().penaltyCount(unit, detail::dayOf(schedule, entity)));
    }

private:
    std::vector<std::vector<int>> daysByTeam_;
    std::vector<int> scoped_;             // teams carrying at least one fact
    mutable std::vector<char> occupied_;  // scratch: day -> team busy there
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_TEAM_UNAVAILABILITY_COST_HPP
