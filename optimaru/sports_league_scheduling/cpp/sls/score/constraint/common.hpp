#ifndef SLS_SCORE_CONSTRAINT_COMMON_HPP
#define SLS_SCORE_CONSTRAINT_COMMON_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include "sls/model/domain.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/run_rows.hpp"

namespace sls {

// What the constraint components share. A unit is a value: one round position, whose members are
// the matches played in it. Unassigned matches belong to no unit and cost nothing.
//
// The constraints work on the round index (LeagueSchedule::roundIndexOf), and most compare matches
// on the same or on adjacent indices, which no single unit has. So three are per round
// (PerMatchConstraint) and the others are global: RoundIndexPairConstraint sums over pairs of
// matches, TeamSideRunConstraint prices the home and away runs, and RepeatMatchOnNextDayCost counts
// each match at most once.
//
// ScoreCalculator::prepare must have run. See docs/adding-a-cost.md for a component of your own.

using DecomposedCalculator = optimaru::DecomposedObjective<LeagueSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<LeagueSchedule>;
using SlsUnitConstraint = optimaru::UnitConstraint<LeagueSchedule>;

// A component's kDefaultWeight as an integer, for the full recompute in int64. Fails to compile
// when a default weight is not integral or the component is on another level.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t fullRecomputeWeight() {
    static_assert(Component::kDefaultLevel == kLevel,
                  "the full recompute sums this constraint into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight,
                  "the full recompute assumes integral default weights");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = fullRecomputeWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kSoftWeight = fullRecomputeWeight<Component, optimaru::Level::Soft>();

namespace detail {

inline void requirePrepared(const LeagueSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "sls constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

// A read-only run of match indices.
struct MatchSpan {
    const int* first;
    const int* last;
    const int* begin() const { return first; }
    const int* end() const { return last; }
    std::size_t size() const { return static_cast<std::size_t>(last - first); }
};

// The matches of one (team, round index) cell. A valid schedule has at most one, so a few are kept
// in place and the spill vector is for the states in between.
class TeamIndexCell {
public:
    MatchSpan matches() const {
        const int* data = spill_.empty() ? inline_ : spill_.data();
        return {data, data + count_};
    }
    void add(int matchIndex) {
        if (spill_.empty() && count_ < kInline) {
            inline_[count_++] = matchIndex;
            return;
        }
        if (spill_.empty()) spill_.assign(inline_, inline_ + count_);
        spill_.push_back(matchIndex);
        ++count_;
    }
    void erase(int matchIndex) {
        int* data = spill_.empty() ? inline_ : spill_.data();
        int at = 0;
        while (data[at] != matchIndex) ++at;
        data[at] = data[count_ - 1];
        --count_;
        if (!spill_.empty()) {
            spill_.pop_back();
            if (count_ <= kInline) {
                std::copy(spill_.begin(), spill_.end(), inline_);
                spill_.clear();
            }
        }
    }

private:
    static constexpr int kInline = 3;
    int count_ = 0;
    int inline_[kInline] = {};
    std::vector<int> spill_;
};

// The cost of one match in its round, which RoundBuckets also adds to the match's guidance cost.
struct MatchTerm {
    virtual ~MatchTerm() = default;
    // The cost of match `matchIndex` in round position `unit`.
    virtual double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const = 0;
};

// The matches on each round index, per team those it hosts and those it visits. The context hears
// every join and leave before the constraints, which read these lists.
//
// On request (trackMatchCosts, applied by the next reset) it also keeps each match's guidance cost:
// its part of the assembly's soft constraints at their weights, where a pair counts for both its
// matches. Only the solver's guided selection reads it, never the score.
class RoundBuckets final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "sls.round_buckets";

    void trackMatchCosts(bool tracking) { tracking_ = tracking; }
    bool tracksMatchCosts() const { return tracking_; }
    void addMatchTerm(const MatchTerm& term, const optimaru::ConstraintMetadata& metadata) {
        terms_.push_back({&term, &metadata, 0.0});
    }

    void reset_once(const LeagueSchedule& schedule) {
        if (!claim_reset()) return;
        schedule_ = &schedule;
        indexCount_ = std::max(schedule.maxRoundIndex + 1, 0);
        const auto cells = static_cast<std::size_t>(schedule.teamCount()) * indexCount_;
        hosting_.assign(cells, {});
        visiting_.assign(cells, {});
        placed_.assign(schedule.matches.size(), 0);
        liveTerms_.clear();
        if (tracking_) {
            for (Term& term : terms_) {
                term.weight = term.metadata->is_hard() ? 0.0 : term.metadata->weight;
                if (term.weight != 0.0) liveTerms_.push_back(term);
            }
        }
        matchCost_.assign(tracking_ ? schedule.matches.size() : 0, 0.0);
        for (std::size_t m = 0; m < schedule.matches.size(); ++m) {
            const int round = schedule.matches[m].round;
            if (round < 0) continue;
            add(static_cast<int>(m), schedule.roundIndexOf(round));
            creditTerms(round, static_cast<int>(m), 1.0);
        }
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int unit, int entity, bool joined) override {
        const int index = schedule_->roundIndexOf(unit);
        creditTerms(unit, entity, joined ? 1.0 : -1.0);
        if (joined) {
            add(entity, index);
            return;
        }
        placed_[static_cast<std::size_t>(entity)] = 0;
        const Match& match = schedule_->matches[static_cast<std::size_t>(entity)];
        hosting_[cell(match.homeTeam, index)].erase(entity);
        visiting_[cell(match.awayTeam, index)].erase(entity);
    }

    // Whether the match is in the lists.
    bool placed(int matchIndex) const { return placed_[static_cast<std::size_t>(matchIndex)] != 0; }
    // Empty for an index outside the schedule.
    MatchSpan hosting(int team, int index) const {
        if (index < 0 || index >= indexCount_) return {nullptr, nullptr};
        return hosting_[cell(team, index)].matches();
    }
    // Empty for an index outside the schedule.
    MatchSpan visiting(int team, int index) const {
        if (index < 0 || index >= indexCount_) return {nullptr, nullptr};
        return visiting_[cell(team, index)].matches();
    }

    // The guidance cost of a match; 0 for an unassigned one.
    double matchCost(int matchIndex) const {
        return matchCost_[static_cast<std::size_t>(matchIndex)];
    }
    // Adds to a match's guidance cost.
    void credit(int matchIndex, double amount) {
        matchCost_[static_cast<std::size_t>(matchIndex)] += amount;
    }

private:
    struct Term {
        const MatchTerm* term;
        const optimaru::ConstraintMetadata* metadata;
        double weight;  // sampled at reset: 0 for a hard term
    };

    std::size_t cell(int team, int index) const {
        return static_cast<std::size_t>(team) * indexCount_ + index;
    }
    void add(int matchIndex, int index) {
        placed_[static_cast<std::size_t>(matchIndex)] = 1;
        const Match& match = schedule_->matches[static_cast<std::size_t>(matchIndex)];
        hosting_[cell(match.homeTeam, index)].add(matchIndex);
        visiting_[cell(match.awayTeam, index)].add(matchIndex);
    }
    void creditTerms(int unit, int matchIndex, double sign) {
        for (const Term& term : liveTerms_) {
            matchCost_[static_cast<std::size_t>(matchIndex)] +=
                    sign * term.weight * term.term->matchCost(*schedule_, unit, matchIndex);
        }
    }

    const LeagueSchedule* schedule_ = nullptr;
    int indexCount_ = 0;
    std::vector<TeamIndexCell> hosting_;   // team x round index
    std::vector<TeamIndexCell> visiting_;  // team x round index
    std::vector<char> placed_;             // per match: in the lists
    bool tracking_ = false;
    std::vector<Term> terms_;      // every per-match term bound to this context
    std::vector<Term> liveTerms_;  // the soft ones at a non-zero weight, while tracking
    // Exact at whole weights. At fractional ones rounding adds up, which only the guidance sees.
    std::vector<double> matchCost_;
};

// Base of the three constraints that read one match and its round. The subclass writes matchCost();
// the cost of a round and its O(1) delta follow from it.
struct PerMatchConstraint : SlsUnitConstraint, MatchTerm {
    using SlsUnitConstraint::SlsUnitConstraint;
    // Not copyable: a copy would share the bound context.
    PerMatchConstraint(const PerMatchConstraint&) = delete;
    PerMatchConstraint& operator=(const PerMatchConstraint&) = delete;

    // The cost also counts toward the guidance cost of the match.
    const char* shared_context_key() const override { return RoundBuckets::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<RoundBuckets>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        optimaru::shared_context_as<RoundBuckets>(context).addMatchTerm(*this, *this);
        buckets_ = &optimaru::shared_context_as<RoundBuckets>(context);
    }

    void on_reset(const LeagueSchedule& schedule) override {
        detail::requirePrepared(schedule);
        buckets_->reset_once(schedule);
    }
    double cost(const LeagueSchedule& schedule, int unit,
                const std::vector<int>& members) const override {
        double total = 0.0;
        for (int matchIndex : members) total += matchCost(schedule, unit, matchIndex);
        return total;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const LeagueSchedule& schedule, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return matchCost(schedule, unit, entity);
    }
    // The delta reads the match and its round only.
    bool supports_change_preview() const override { return true; }

private:
    RoundBuckets* buckets_ = nullptr;
};

// Base of the constraints whose total is a sum over pairs of matches on the same or on adjacent
// round indices. The subclass lists the pairs of one match (forEachPair), read off RoundBuckets.
struct RoundIndexPairConstraint : optimaru::MemberChangeGlobalConstraint<LeagueSchedule> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;
    // Not copyable: a copy would share the bound context.
    RoundIndexPairConstraint(const RoundIndexPairConstraint&) = delete;
    RoundIndexPairConstraint& operator=(const RoundIndexPairConstraint&) = delete;

    // Takes each pair: the other match and the cost.
    struct PairSink {
        virtual void pair(int partner, std::int64_t cost) = 0;

    protected:
        ~PairSink() = default;
    };

    const char* shared_context_key() const override { return RoundBuckets::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<RoundBuckets>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        buckets_ = &optimaru::shared_context_as<RoundBuckets>(context);
    }

    void reset(const LeagueSchedule& schedule,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        detail::requirePrepared(schedule);
        buckets_->reset_once(schedule);
        credit_ = buckets_->tracksMatchCosts() && !is_hard() ? weight : 0.0;
        // Each pair comes up twice, once from each match.
        std::int64_t twice = 0;
        for (std::size_t m = 0; m < schedule.matches.size(); ++m) {
            const int round = schedule.matches[m].round;
            if (round < 0) continue;
            const std::int64_t own =
                    marginal(schedule, static_cast<int>(m), schedule.roundIndexOf(round));
            twice += own;
            if (credit_ != 0.0)
                buckets_->credit(static_cast<int>(m), credit_ * static_cast<double>(own));
        }
        total_ = twice / 2;
    }

    // The context has already changed: on a join the match is in the lists, on a leave it is gone,
    // and in both halves of a move (on_member_moved, a leave then a join) it is on its new index. A
    // subclass skips the match itself where it could meet it.
    void on_member_changed(const LeagueSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        const int index = schedule.roundIndexOf(unit);
        const double sign = joined ? 1.0 : -1.0;
        if (credit_ == 0.0) {
            const std::int64_t change = marginal(schedule, entity, index);
            total_ += joined ? change : -change;
            return;
        }
        Credit credit(*buckets_, sign * credit_);
        forEachPair(schedule, entity, index, credit);
        total_ += joined ? credit.total : -credit.total;
        buckets_->credit(entity, sign * credit_ * static_cast<double>(credit.total));
    }

    double cost() const override { return static_cast<double>(total_); }

    // The match is still on its old index; every marginal leaves the match itself out.
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const LeagueSchedule& schedule, int entity, int from_unit,
                               int to_unit) const override {
        std::int64_t total = total_;
        if (from_unit >= 0) total -= marginal(schedule, entity, schedule.roundIndexOf(from_unit));
        if (to_unit >= 0) total += marginal(schedule, entity, schedule.roundIndexOf(to_unit));
        return static_cast<double>(total);
    }

    // What match `matchIndex` adds on round index `index`: the sum over forEachPair, unless the
    // subclass has a faster count.
    virtual std::int64_t marginal(const LeagueSchedule& schedule, int matchIndex, int index) const {
        Sum sum;
        forEachPair(schedule, matchIndex, index, sum);
        return sum.total;
    }

protected:
    // A subclass that pairs on the same index must skip the match itself.
    MatchSpan hosting(int team, int index) const { return buckets_->hosting(team, index); }
    bool placed(int matchIndex) const { return buckets_->placed(matchIndex); }
    MatchSpan visiting(int team, int index) const { return buckets_->visiting(team, index); }

    // Hands every pair of `matchIndex` on round index `index` with the matches in the lists to
    // `sink`.
    virtual void forEachPair(const LeagueSchedule& schedule, int matchIndex, int index,
                             PairSink& sink) const = 0;

private:
    struct Sum final : PairSink {
        std::int64_t total = 0;
        void pair(int /*partner*/, std::int64_t cost) override { total += cost; }
    };
    struct Credit final : PairSink {
        Credit(RoundBuckets& buckets, double weight) : buckets(buckets), weight(weight) {}
        RoundBuckets& buckets;
        double weight;
        std::int64_t total = 0;
        void pair(int partner, std::int64_t cost) override {
            total += cost;
            buckets.credit(partner, weight * static_cast<double>(cost));
        }
    };

    RoundBuckets* buckets_ = nullptr;
    double credit_ = 0.0;  // the weight the pairs are credited at; 0 = not tracking
    std::int64_t total_ = 0;
};

// Base of the two run constraints: the matches per (team, round index) in an optimaru::RunRows,
// which prices only the run through an index that became occupied or empty.
struct TeamSideRunConstraint : optimaru::MemberChangeGlobalConstraint<LeagueSchedule> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;

    // The team whose side this is (home or away).
    virtual int teamOf(const Match& match) const = 0;

    void reset(const LeagueSchedule& schedule,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(schedule);
        runs_.reset(schedule.teamCount(), schedule.maxRoundIndex + 1);
        total_ = 0;
        for (std::size_t unit = 0; unit < members_per_unit.size(); ++unit) {
            const int index = schedule.roundIndexOf(static_cast<int>(unit));
            for (int matchIndex : members_per_unit[unit]) {
                runs_.add(teamOf(schedule.matches[matchIndex]), index, +1);
            }
        }
        for (int team = 0; team < schedule.teamCount(); ++team)
            total_ += runs_.row_cost(team, ScoreCalculator::runCost);
    }

    void on_member_changed(const LeagueSchedule& schedule, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        const int index = schedule.roundIndexOf(unit);
        const int team = teamOf(schedule.matches[entity]);
        total_ += runs_.change(team, index, joined ? 1 : -1, ScoreCalculator::runCost);
    }

    double cost() const override { return static_cast<double>(total_); }

    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const LeagueSchedule& schedule, int entity, int from_unit,
                               int to_unit) const override {
        const int from = from_unit >= 0 ? schedule.roundIndexOf(from_unit) : -1;
        const int to = to_unit >= 0 ? schedule.roundIndexOf(to_unit) : -1;
        return static_cast<double>(total_ + runs_.preview_move(teamOf(schedule.matches[entity]),
                                                               from, to, ScoreCalculator::runCost));
    }

private:
    optimaru::RunRows runs_;  // (team, round index) -> matches on that side
    std::int64_t total_ = 0;
};

}  // namespace sls

#endif  // SLS_SCORE_CONSTRAINT_COMMON_HPP
