#ifndef SLS_SCORE_CONSTRAINT_REPEAT_MATCH_ON_NEXT_DAY_COST_HPP
#define SLS_SCORE_CONSTRAINT_REPEAT_MATCH_ON_NEXT_DAY_COST_HPP

#include "sls/score/constraint/common.hpp"

namespace sls {

// Matches whose reversed match is on the next round index:
//
//   cost = number of matches m on i with a match reverse(m) on i + 1
//
// A match counts once however many reversed matches there are, so this is no sum over pairs. Two
// counters per (pair, index) keep it: the matches of the pair, and the matches whose reverse is the
// pair. A moved match can change its own indicator, and it flips those of the matches on the index
// before when its pair count crosses 0 <-> 1.
struct RepeatMatchOnNextDayCost final : optimaru::MemberChangeGlobalConstraint<LeagueSchedule> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RepeatMatchOnNextDayCost(double weight = kDefaultWeight)
        : MemberChangeGlobalConstraint("repeatMatchOnNextDayCost", weight, kDefaultLevel) {}

    void reset(const LeagueSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(schedule);
        indexCount_ = schedule.maxRoundIndex + 1;
        const std::size_t cells = static_cast<std::size_t>(schedule.pairCount) * indexCount_;
        pairAt_.assign(cells, 0);
        reverseAt_.assign(cells, 0);
        total_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            const int index = schedule.roundIndexOf(static_cast<int>(unit));
            for (int matchIndex : members_per_unit[unit])
                apply(schedule, matchIndex, index, /*joined=*/true);
        }
    }

    void on_member_changed(const LeagueSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        apply(schedule, entity, schedule.roundIndexOf(unit), joined);
    }

    double cost() const override { return static_cast<double>(total_); }

    // The match is still counted on its old index, only in the cell of its own pair.
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const LeagueSchedule& schedule, int entity, int from_unit,
                               int to_unit) const override {
        const Match& match = schedule.matches[entity];
        const int from = from_unit >= 0 ? schedule.roundIndexOf(from_unit) : -1;
        const int to = to_unit >= 0 ? schedule.roundIndexOf(to_unit) : -1;
        std::int64_t total = total_;
        if (from >= 0) {
            total -= ownIndicator(match.reversePairId, from);
            total -= crossings(match.pairId, from, /*counted=*/1);
        }
        if (to >= 0) {
            total += ownIndicator(match.reversePairId, to);
            total += crossings(match.pairId, to, /*counted=*/to == from ? 1 : 0);
        }
        return static_cast<double>(total);
    }

private:
    void apply(const LeagueSchedule& schedule, int matchIndex, int index, bool joined) {
        const Match& match = schedule.matches[matchIndex];
        const int pair = match.pairId;
        const int reverse = match.reversePairId;
        if (joined) {
            total_ += ownIndicator(reverse, index);
            total_ += crossings(pair, index);
            if (pair >= 0) ++pairAt_[cell(pair, index)];
            if (reverse >= 0) ++reverseAt_[cell(reverse, index)];
            return;
        }
        if (pair >= 0) --pairAt_[cell(pair, index)];
        if (reverse >= 0) --reverseAt_[cell(reverse, index)];
        total_ -= ownIndicator(reverse, index);
        total_ -= crossings(pair, index);
    }

    // 1 when the reversed match is on the next index.
    std::int64_t ownIndicator(int reversePair, int index) const {
        if (reversePair < 0 || index + 1 >= indexCount_) return 0;
        return pairAt_[cell(reversePair, index + 1)] > 0 ? 1 : 0;
    }

    // How many matches on the index before change their indicator because this match's pair count
    // on `index` crosses 0 <-> 1. `counted` is how often the match itself is in that count.
    std::int64_t crossings(int pair, int index, std::int64_t counted = 0) const {
        if (pair < 0 || index - 1 < 0) return 0;
        // On a join the match is not counted yet, on a leave it no longer is, so 0 is the crossing
        // in both directions.
        if (pairAt_[cell(pair, index)] != counted) return 0;
        return reverseAt_[cell(pair, index - 1)];
    }

    std::size_t cell(int pair, int index) const {
        return static_cast<std::size_t>(pair) * indexCount_ + index;
    }

    int indexCount_ = 0;
    std::vector<std::int64_t> pairAt_;     // (pair, index) -> matches there
    std::vector<std::int64_t> reverseAt_;  // (pair, index) -> matches whose reverse is the pair
    std::int64_t total_ = 0;
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_REPEAT_MATCH_ON_NEXT_DAY_COST_HPP
