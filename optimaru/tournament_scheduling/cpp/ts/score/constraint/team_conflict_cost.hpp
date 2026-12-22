#ifndef TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
#define TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP

#include "ts/score/constraint/common.hpp"

namespace ts {

// Hard, weight 1: teamConflictCost — a team double-booked on one day. Raw
// cost per team = the number of pairs of assignments it holds on the same day
// (C(c, 2) per (team, day) cell, summed over the team's days), so 0 = the team
// plays at most once per day.
// A sum over the pairs INSIDE one unit, so the exact delta of one assignment
// joining or leaving is the number of other members sharing its day.
struct TeamConflictCost final : TeamDaysConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeamConflictCost(double weight = kDefaultWeight)
        : TeamDaysConstraint("teamConflictCost", weight, kDefaultLevel) {}
    void on_reset(const TournamentSchedule& schedule) override {
        TeamDaysConstraint::on_reset(schedule);
        perDay_.assign(schedule.dayCount(), 0);
    }
    double cost(const TournamentSchedule& schedule, int /*unit*/,
                const std::vector<int>& members) const override {
        // Counting into a scratch histogram makes this O(members) instead of
        // O(members^2); the scratch is left zeroed for the next call.
        std::int64_t pairs = 0;
        for (int assignment : members) pairs += perDay_[detail::dayOf(schedule, assignment)]++;
        for (int assignment : members) perDay_[detail::dayOf(schedule, assignment)] = 0;
        return static_cast<double>(pairs);
    }
    bool supports_delta() const override { return true; }
    // The pairs the assignment makes with the team's other assignments on its
    // day: one lookup in the shared TeamDays.
    double delta_cost(const TournamentSchedule& /*schedule*/, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(days().othersOnDay(unit, entity));
    }

private:
    // Scratch histogram, sized once per reset (mutable because cost() is
    // const by contract; the calculator drives one solve per instance).
    mutable std::vector<int> perDay_;
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
