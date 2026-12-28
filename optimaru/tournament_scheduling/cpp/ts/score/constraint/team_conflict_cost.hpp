#ifndef TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
#define TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP

#include "ts/score/constraint/common.hpp"

namespace ts {

// A team with several assignments on one day. Per team: C(c, 2) for the c assignments of a day,
// summed over the days. One that joins or leaves changes it by the team's other assignments on that
// day.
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
        // O(members) with the scratch counts, which are left at zero for the next call.
        std::int64_t pairs = 0;
        for (int assignment : members) pairs += perDay_[detail::dayOf(schedule, assignment)]++;
        for (int assignment : members) perDay_[detail::dayOf(schedule, assignment)] = 0;
        return static_cast<double>(pairs);
    }
    bool supports_delta() const override { return true; }
    // One lookup in TeamDays.
    double delta_cost(const TournamentSchedule& /*schedule*/, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(days().othersOnDay(unit, entity));
    }

private:
    // Sized once per reset; mutable because cost() is const.
    mutable std::vector<int> perDay_;
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_TEAM_CONFLICT_COST_HPP
