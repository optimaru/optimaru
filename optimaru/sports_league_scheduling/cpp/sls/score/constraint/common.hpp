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

// ---------------------------------------------------------------------------
// Plugin-style constraint components (the school-timetabling pattern)
// ---------------------------------------------------------------------------
// The ten constraints of this use case, one small component each on the
// engine's DecomposedObjective. Every solve scores on an assembly of them: the
// default one (defaultConstraints()) or the caller's picks.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one round POSITION; members are the matches played in it. Unassigned
// matches (round == -1) belong to no unit and contribute nothing.
//
// Every constraint of this domain is keyed by the round INDEX rather than the
// position (LeagueSchedule::roundIndexOf), and most of them relate matches on
// ADJACENT indices, which no single unit owns. So only the three rules that
// read one match and its own round are UnitConstraints; the rest are
// GlobalConstraints on the on_member_changed fast path, over one of three
// shared bases below:
//
//   RoundIndexPairConstraint  a sum over match PAIRS keyed by round index
//                             (same index, or index and index + 1). The
//                             subclass writes the marginal of one match
//                             against the other occupants of the indices it
//                             can pair with, read off the shared RoundBuckets
//                             context; join adds it once the match is in its
//                             bucket, leave subtracts it once the match left,
//                             which makes the aggregate exactly reversible.
//   TeamSideRunConstraint     the consecutive home/away run penalties: a
//                             per-(team, index) optimaru::RunRows that
//                             reprices only the run a move touches.
//   (repeat_match_on_next_day_cost.hpp carries its own state: its cost is a
//    clamped per-match indicator, not a pair sum.)
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md. An assembly of all ten components at
// their default weights scores bit-for-bit like ScoreCalculator::score.
//
// The pattern every component follows (score/constraint/<subject>_cost.hpp, one
// component per header):
//   - the struct is named <Subject>Cost and its registry name is the struct
//     name with a lower-case first letter ("teamConflictCost"), which the
//     Python bindings see as snake_case ("team_conflict_cost");
//   - its defaults are declared ONCE, as `static constexpr double
//     kDefaultWeight` and `static constexpr optimaru::Level kDefaultLevel`,
//     and the constructor takes the weight first (`explicit
//     X(double weight = kDefaultWeight)`). defaultConstraints().info() —
//     and so the Python constraint_info() and the CP-SAT reference's
//     defaults — read them off the components; nothing restates them;
//   - the level is the `level` member (optimaru::Level::Hard / Soft; this
//     domain has no medium level), `is_hard()` reads it. Weight, level and
//     exponent are assembly-time metadata, not part of the cost: override
//     them per instance through the validated setters or the assembly's
//     named edits. The travel-hop rules cost plain kilometres at weight 1,
//     and workdayClassicMatchesCost carries x 1'000.
//
// Every component requires ScoreCalculator::prepare(schedule) to have run
// (both solve() overloads call it).

using DecomposedCalculator = optimaru::DecomposedObjective<LeagueSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<LeagueSchedule>;
using SlsUnitConstraint = optimaru::UnitConstraint<LeagueSchedule>;

// A component's kDefaultWeight as an exact integer, for the full recompute
// (ScoreCalculator's Breakdown weighted totals), which is the default
// assembly computed in int64. Fails to compile if a default weight stops
// being integral or if a component leaves the level the full recompute sums
// it into.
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

// A read-only run of match indices: what RoundBuckets hands out.
struct MatchSpan {
    const int* first;
    const int* last;
    const int* begin() const { return first; }
    const int* end() const { return last; }
    std::size_t size() const { return static_cast<std::size_t>(last - first); }
};

// The matches of one (team, round index) cell, a few in place: a team plays
// one match per round index in a valid schedule, so the spill vector is for
// the passing states of a search.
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

// A per-match term of a constraint, read off the match and the round it is in
// (PerMatchConstraint): what the shared RoundBuckets context adds to a match's
// guidance cost.
struct MatchTerm {
    virtual ~MatchTerm() = default;
    // The penalty units match `matchIndex` incurs while played in round
    // position `unit`.
    virtual double matchCost(const LeagueSchedule& schedule, int unit, int matchIndex) const = 0;
};

// The matches on each round index, kept up from every join and leave before the
// constraints hear it: for each team the ones it hosts (hosting) and visits
// (visiting), usually one or none. The round-index pair constraints read these
// lists.
//
// On request (trackMatchCosts, which the next reset applies) it also keeps
// each match's guidance cost: what the match carries of the assembly's soft
// constraints at their weights, its own terms plus every pair term it takes
// part in, credited to both matches of the pair. The solver's guided selection
// reads it (the costliest of a few drawn matches); the score never does. The
// per-match terms it sums itself; the round-index pair constraints credit
// their pairs (RoundIndexPairConstraint).
class RoundBuckets final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "sls.round_buckets";

    void trackMatchCosts(bool tracking) { tracking_ = tracking; }
    bool tracksMatchCosts() const { return tracking_; }
    void addMatchTerm(const MatchTerm& term, const optimaru::ConstraintMetadata& metadata) {
        terms_.push_back({&term, &metadata, 0.0});
    }

    void resetOnce(const LeagueSchedule& schedule) {
        if (!claimReset()) return;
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

    // Whether the match is in the lists: assigned, and its join heard.
    bool placed(int matchIndex) const { return placed_[static_cast<std::size_t>(matchIndex)] != 0; }
    // The matches `team` hosts on round index `index`; empty outside the schedule.
    MatchSpan hosting(int team, int index) const {
        if (index < 0 || index >= indexCount_) return {nullptr, nullptr};
        return hosting_[cell(team, index)].matches();
    }
    // The matches `team` visits on round index `index`; empty outside the schedule.
    MatchSpan visiting(int team, int index) const {
        if (index < 0 || index >= indexCount_) return {nullptr, nullptr};
        return visiting_[cell(team, index)].matches();
    }

    // A match's guidance cost (trackMatchCosts); 0 for an unassigned match.
    double matchCost(int matchIndex) const {
        return matchCost_[static_cast<std::size_t>(matchIndex)];
    }
    // Adds `amount` to a match's guidance cost: a pair constraint's credit.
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
    // Exact at whole weights; at fractional ones it carries the rounding of its
    // updates, which only the guidance sees.
    std::vector<double> matchCost_;
};

// ---------------------------------------------------------------------------
// Per-match unit constraints
// ---------------------------------------------------------------------------
// Shared base of the three rules that read one match and the round it is in:
// their cost is a sum of independent per-(match, round) terms, so the
// subclass writes `matchCost` only and both the full re-cost and the exact
// O(1) delta follow from it.
struct PerMatchConstraint : SlsUnitConstraint, MatchTerm {
    using SlsUnitConstraint::SlsUnitConstraint;
    // Not copyable: a copy would share the bound context.
    PerMatchConstraint(const PerMatchConstraint&) = delete;
    PerMatchConstraint& operator=(const PerMatchConstraint&) = delete;

    // The match's term also counts toward its guidance cost (RoundBuckets).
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
        buckets_->resetOnce(schedule);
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
    // The delta reads the match and the round only; the context is for the
    // guidance cost.
    bool supports_change_preview() const override { return true; }

private:
    RoundBuckets* buckets_ = nullptr;
};

// ---------------------------------------------------------------------------
// Round-index pair constraints
// ---------------------------------------------------------------------------
// Shared base of the rules whose total is a sum over match pairs keyed by the
// round index. The matches are bucketed in the shared RoundBuckets context,
// which hears every join and leave first; the subclass lists the pairs of one
// match against the other matches it can pair with (forEachPair).
struct RoundIndexPairConstraint : optimaru::MemberChangeGlobalConstraint<LeagueSchedule> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;
    // Not copyable: a copy would share the bound context.
    RoundIndexPairConstraint(const RoundIndexPairConstraint&) = delete;
    RoundIndexPairConstraint& operator=(const RoundIndexPairConstraint&) = delete;

    // Hears the pairs forEachPair lists: the other match and the pair's cost.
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
        buckets_->resetOnce(schedule);
        credit_ = buckets_->tracksMatchCosts() && !is_hard() ? weight : 0.0;
        // Every pair is counted once from each of its two matches.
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

    // The context has already moved the match: on a join it is in the lists,
    // on a leave it is gone, and on a move (on_member_moved, a leave then a
    // join) it is on its new index for both halves. A subclass skips the match
    // itself where it could meet it.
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

    // The match is still on its old index; every marginal leaves the match out.
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const LeagueSchedule& schedule, int entity, int from_unit,
                               int to_unit) const override {
        std::int64_t total = total_;
        if (from_unit >= 0) total -= marginal(schedule, entity, schedule.roundIndexOf(from_unit));
        if (to_unit >= 0) total += marginal(schedule, entity, schedule.roundIndexOf(to_unit));
        return static_cast<double>(total);
    }

    // The pair terms match `matchIndex` on round index `index` contributes:
    // their sum over forEachPair, unless the subclass counts it faster.
    virtual std::int64_t marginal(const LeagueSchedule& schedule, int matchIndex, int index) const {
        Sum sum;
        forEachPair(schedule, matchIndex, index, sum);
        return sum.total;
    }

protected:
    // The matches `team` hosts or visits on round index `index` (RoundBuckets);
    // a subclass that pairs on the same index skips the match itself.
    MatchSpan hosting(int team, int index) const { return buckets_->hosting(team, index); }
    bool placed(int matchIndex) const { return buckets_->placed(matchIndex); }
    MatchSpan visiting(int team, int index) const { return buckets_->visiting(team, index); }

    // Every pair match `matchIndex` on round index `index` forms with the other
    // matches now in the buckets, each handed to `sink` with its cost.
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

// ---------------------------------------------------------------------------
// Consecutive home/away run constraints
// ---------------------------------------------------------------------------
// Shared base of the two run penalties: a per-(team, round index) count in
// an optimaru::RunRows, which reprices only the run through the round index
// that turned occupied or empty (ScoreCalculator::runCost per run).
struct TeamSideRunConstraint : optimaru::MemberChangeGlobalConstraint<LeagueSchedule> {
    using MemberChangeGlobalConstraint::MemberChangeGlobalConstraint;

    // Which team of the match this side tracks (home or away).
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
            total_ += runs_.rowCost(team, ScoreCalculator::runCost);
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
