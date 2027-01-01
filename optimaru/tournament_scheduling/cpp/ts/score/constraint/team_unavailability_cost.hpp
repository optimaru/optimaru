#ifndef TS_SCORE_CONSTRAINT_TEAM_UNAVAILABILITY_COST_HPP
#define TS_SCORE_CONSTRAINT_TEAM_UNAVAILABILITY_COST_HPP

#include "ts/score/constraint/common.hpp"

namespace ts {

// A team playing on a day it is unavailable. Per team: its UnavailabilityPenalty facts whose day
// has at least one assignment. Per fact: two facts for one day cost 2, three assignments on one
// fact cost 1.
//
// Evaluates only the teams with a fact. The cost changes only with the team's first or last
// assignment on a day, which TeamDays answers in O(1).
struct TeamUnavailabilityCost final : TeamDaysConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeamUnavailabilityCost(double weight = kDefaultWeight)
        : TeamDaysConstraint("teamUnavailabilityCost", weight, kDefaultLevel) {}
    void on_reset(const TournamentSchedule& schedule) override {
        TeamDaysConstraint::on_reset(schedule);
        // Per team, the days it is unavailable, one entry per fact (duplicates stay).
        daysByTeam_.assign(schedule.teamCount(), {});
        for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
            // The same filter as in TeamDays::reset_once, so that cost and delta count the same
            // facts.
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
    // Only the team's first or last assignment on a day changes the cost, by the facts of that day.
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
