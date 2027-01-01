#ifndef TS_SCORE_CONSTRAINT_CONFRONTATION_COUNT_IMBALANCE_COST_HPP
#define TS_SCORE_CONSTRAINT_CONFRONTATION_COUNT_IMBALANCE_COST_HPP

#include "ts/score/constraint/common.hpp"
#include "optimaru/score/constraint/fairness.hpp"

namespace ts {

// How unevenly the meetings are spread over the pairs of teams. Two teams meet once per pair of
// assignments they have on one day. One total: the unfairness of the meetings per pair,
// sqrt(sum(count^2) - sum(count)^2 / n), rounded to 6 significant digits, over the pairs that meet
// at all.
//
// Global, because a pair is in no single unit. It keeps the assignments per (day, team), the counts
// per pair and three aggregates: a join or leave costs O(teams) and undoes exactly.
struct ConfrontationCountImbalanceCost final : MemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ConfrontationCountImbalanceCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("confrontationCountImbalanceCost", weight, kDefaultLevel) {}

    void reset(const TournamentSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        teamCount_ = schedule.teamCount();
        dayCount_ = schedule.dayCount();
        cells_.assign(static_cast<std::size_t>(teamCount_) * dayCount_, 0);
        pairs_.assign(static_cast<std::size_t>(teamCount_) * teamCount_, 0);
        sum_ = 0;
        sumSquares_ = 0;
        loaded_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            for (int assignment : members_per_unit[unit])
                apply(schedule, static_cast<int>(unit), assignment, true);
        }
    }

    void on_member_changed(const TournamentSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        apply(schedule, unit, entity, joined);
    }

    // A move between two teams on one day: one walk over the day's teams instead of two. The counts
    // change in the order of the leave, then the join, so the aggregates are the same integers.
    void on_member_moved(const TournamentSchedule& schedule, int entity, int from_unit,
                         const std::vector<int>& from_members, int to_unit,
                         const std::vector<int>& to_members) override {
        if (from_unit == to_unit) {
            MemberChangeGlobalConstraint::on_member_moved(schedule, entity, from_unit, from_members,
                                                          to_unit, to_members);
            return;
        }
        const int day = detail::dayOf(schedule, entity);
        std::int64_t* cells = &cells_[cellOffset(0, day)];
        --cells[from_unit];
        for (int other = 0; other < teamCount_; ++other) {
            if (other == from_unit || other == to_unit) continue;
            const std::int64_t occupancy = cells[other];
            if (occupancy > 0) {
                addConfrontations(from_unit, other, -occupancy);
                addConfrontations(to_unit, other, occupancy);
            }
        }
        if (cells[to_unit] > 0) addConfrontations(from_unit, to_unit, -cells[to_unit]);
        if (cells[from_unit] > 0) addConfrontations(to_unit, from_unit, cells[from_unit]);
        ++cells[to_unit];
    }

    double cost() const override {
        return optimaru::unfairness_from_aggregates(sum_, sumSquares_, loaded_);
    }

private:
    // One assignment of `team` joins or leaves its day. A join counts the meetings before it raises
    // the cell, a leave after it lowers the cell, so that each undoes the other exactly.
    void apply(const TournamentSchedule& schedule, int team, int assignmentIndex, bool joined) {
        const int day = detail::dayOf(schedule, assignmentIndex);
        const std::size_t cell = cellOffset(team, day);
        if (!joined) --cells_[cell];
        for (int other = 0; other < teamCount_; ++other) {
            if (other == team) continue;
            const std::int64_t occupancy = cells_[cellOffset(other, day)];
            if (occupancy > 0) addConfrontations(team, other, joined ? occupancy : -occupancy);
        }
        if (joined) ++cells_[cell];
    }

    void addConfrontations(int first, int second, std::int64_t delta) {
        if (first > second) {
            const int swap = first;
            first = second;
            second = swap;
        }
        std::int64_t& count = pairs_[static_cast<std::size_t>(first) * teamCount_ + second];
        if (count == 0 && delta > 0) ++loaded_;
        sum_ += delta;
        sumSquares_ += (count + delta) * (count + delta) - count * count;
        count += delta;
        if (count == 0 && delta < 0) --loaded_;
    }

    // Day-major: a change walks one day's teams, which are side by side.
    std::size_t cellOffset(int team, int day) const {
        return static_cast<std::size_t>(day) * teamCount_ + team;
    }

    int teamCount_ = 0;
    int dayCount_ = 0;
    std::vector<std::int64_t> cells_;  // (day, team) -> assignment count
    std::vector<std::int64_t> pairs_;  // (t1, t2), t1 < t2 -> confrontations
    std::int64_t sum_ = 0;
    std::int64_t sumSquares_ = 0;
    int loaded_ = 0;  // team pairs with >= 1 confrontation
};

}  // namespace ts

#endif  // TS_SCORE_CONSTRAINT_CONFRONTATION_COUNT_IMBALANCE_COST_HPP
