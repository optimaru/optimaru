#include "sls/score/calculation/incremental_calculator.hpp"

#include <cstddef>
#include <cstdint>

#include "sls/constraints.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "optimaru/score/levels.hpp"

namespace sls {

namespace {

// The same default weights the components and Breakdown's totals read
// (integral and on the level they are summed into; kHardWeight / kSoftWeight
// in sls/score/constraint/common.hpp check both).
constexpr std::int64_t kTeamConflictWeight = kHardWeight<TeamConflictCost>;
constexpr std::int64_t kConsecutiveWeight = kHardWeight<ConsecutiveHomeMatchesCost>;
static_assert(kConsecutiveWeight == kHardWeight<ConsecutiveAwayMatchesCost>,
              "consecutive_ sums the home and the away runs at one weight");
constexpr std::int64_t kRepeatWeight = kHardWeight<RepeatMatchOnNextDayCost>;
constexpr std::int64_t kStartHopWeight = kSoftWeight<StartToAwayHopCost>;
constexpr std::int64_t kHomeAwayHopWeight = kSoftWeight<HomeToAwayHopCost>;
constexpr std::int64_t kAwayAwayHopWeight = kSoftWeight<AwayToAwayHopCost>;
constexpr std::int64_t kAwayHomeHopWeight = kSoftWeight<AwayToHomeHopCost>;
constexpr std::int64_t kEndHopWeight = kSoftWeight<AwayToEndHopCost>;
// Soft weight of one classic match outside a weekend/holiday round (the
// 1000-per-match penalty, workdayClassicMatchesCost's default).
constexpr std::int64_t kClassicWeight = kSoftWeight<WorkdayClassicMatchesCost>;

}  // namespace

void SportsLeagueIncrementalScoreCalculator::rebuild(LeagueSchedule& solution) {
    ScoreCalculator::prepare(solution);
    schedule_ = &solution;
    indexCount_ = solution.maxRoundIndex + 1;

    roundMatches_.assign(indexCount_, {});
    posInRound_.assign(solution.matches.size(), -1);
    homeRuns_.reset(solution.teamCount(), indexCount_);
    awayRuns_.reset(solution.teamCount(), indexCount_);
    pairCnt_.assign(static_cast<std::size_t>(solution.pairCount) * indexCount_, 0);

    teamConflict_ = 0;
    consecutive_ = 0;
    repeat_ = 0;
    startHop_ = 0;
    homeAwayHop_ = 0;
    awayAwayHop_ = 0;
    awayHomeHop_ = 0;
    endHop_ = 0;
    classic_ = 0;

    matchCost_.assign(solution.matches.size(), 0);

    assign_.assign(solution.matches.size(), -1);
    for (int m = 0; m < solution.matchCount(); ++m) {
        const int round = solution.matches[m].round;
        assign_[m] = round;
        if (round >= 0) insert(m, round);
    }
}

// Adds match `matchIndex` at round position `round`, accumulating the deltas
// against the OTHER matches already registered. The match enters the
// roundMatches_ bucket only at the very end, so every scan below sees
// everyone but itself.
void SportsLeagueIncrementalScoreCalculator::insert(int matchIndex, int round) {
    const Match& match = schedule_->matches[matchIndex];
    const int ri = schedule_->roundIndexOf(round);

    // hard 1: same-round pairs sharing a team (shared-both still counts once).
    for (int other : roundMatches_[ri]) {
        const Match& o = schedule_->matches[other];
        if (o.homeTeam == match.homeTeam || o.homeTeam == match.awayTeam ||
            o.awayTeam == match.homeTeam || o.awayTeam == match.awayTeam) {
            ++teamConflict_;
        }
    }

    // soft 6-8: hop pairs (match, y) with y on round index ri + 1. Every hop
    // is credited to both matches of the pair (see matchCost_).
    if (ri + 1 < indexCount_) {
        for (int other : roundMatches_[ri + 1]) {
            const Match& y = schedule_->matches[other];
            std::int64_t hop = 0;
            if (y.awayTeam == match.homeTeam) {
                const int d = schedule_->distance(match.homeTeam, y.homeTeam);
                homeAwayHop_ += d;
                hop += kHomeAwayHopWeight * d;
            }
            if (y.awayTeam == match.awayTeam) {
                const int d = schedule_->distance(match.homeTeam, y.homeTeam);
                awayAwayHop_ += d;
                hop += kAwayAwayHopWeight * d;
            }
            if (y.homeTeam == match.awayTeam) {
                const int d = schedule_->distance(match.homeTeam, match.awayTeam);
                awayHomeHop_ += d;
                hop += kAwayHomeHopWeight * d;
            }
            matchCost_[matchIndex] += hop;
            matchCost_[other] += hop;
        }
    }
    // soft 6-8: hop pairs (x, match) with x on round index ri - 1.
    if (ri > 0) {
        for (int other : roundMatches_[ri - 1]) {
            const Match& x = schedule_->matches[other];
            std::int64_t hop = 0;
            if (match.awayTeam == x.homeTeam) {
                const int d = schedule_->distance(x.homeTeam, match.homeTeam);
                homeAwayHop_ += d;
                hop += kHomeAwayHopWeight * d;
            }
            if (match.awayTeam == x.awayTeam) {
                const int d = schedule_->distance(x.homeTeam, match.homeTeam);
                awayAwayHop_ += d;
                hop += kAwayAwayHopWeight * d;
            }
            if (match.homeTeam == x.awayTeam) {
                const int d = schedule_->distance(x.homeTeam, x.awayTeam);
                awayHomeHop_ += d;
                hop += kAwayHomeHopWeight * d;
            }
            matchCost_[matchIndex] += hop;
            matchCost_[other] += hop;
        }
    }

    // hard 4: the match's own predicate (a reversed fixture on ri + 1), plus
    // the reversed fixtures on ri - 1 that this match newly satisfies (their
    // predicate flips only when no same-pair match sat on ri before).
    if (match.reversePairId >= 0) {
        if (ri + 1 < indexCount_ && pairCnt_[pairRoundOffset(match.reversePairId, ri + 1)] > 0) {
            ++repeat_;
        }
        if (ri > 0 && pairCnt_[pairRoundOffset(match.pairId, ri)] == 0) {
            repeat_ += pairCnt_[pairRoundOffset(match.reversePairId, ri - 1)];
        }
    }
    ++pairCnt_[pairRoundOffset(match.pairId, ri)];

    // soft 5 + 9: first/last round-index hops.
    if (ri == 0 || !schedule_->roundIndexExists[ri - 1]) {
        const int d = schedule_->distance(match.awayTeam, match.homeTeam);
        startHop_ += d;
        matchCost_[matchIndex] += kStartHopWeight * d;
    }
    if (ri + 1 >= indexCount_ || !schedule_->roundIndexExists[ri + 1]) {
        const int d = schedule_->distance(match.homeTeam, match.awayTeam);
        endHop_ += d;
        matchCost_[matchIndex] += kEndHopWeight * d;
    }

    // soft 10: classic match outside weekends/holidays.
    if (match.classicMatch && !schedule_->rounds[round].weekendOrHoliday) {
        ++classic_;
        matchCost_[matchIndex] += kClassicWeight;
    }

    // hard 2 + 3: consecutive home/away runs.
    consecutive_ += homeRuns_.change(match.homeTeam, ri, +1, ScoreCalculator::runCost) +
                    awayRuns_.change(match.awayTeam, ri, +1, ScoreCalculator::runCost);

    posInRound_[matchIndex] = static_cast<int>(roundMatches_[ri].size());
    roundMatches_[ri].push_back(matchIndex);
}

// Exact mirror of insert: leave the bucket first, then subtract the deltas
// against the remaining matches.
void SportsLeagueIncrementalScoreCalculator::retract(int matchIndex, int round) {
    const Match& match = schedule_->matches[matchIndex];
    const int ri = schedule_->roundIndexOf(round);

    std::vector<int>& bucket = roundMatches_[ri];
    const int pos = posInRound_[matchIndex];
    bucket[pos] = bucket.back();
    posInRound_[bucket[pos]] = pos;
    bucket.pop_back();
    posInRound_[matchIndex] = -1;

    consecutive_ += homeRuns_.change(match.homeTeam, ri, -1, ScoreCalculator::runCost) +
                    awayRuns_.change(match.awayTeam, ri, -1, ScoreCalculator::runCost);

    if (match.classicMatch && !schedule_->rounds[round].weekendOrHoliday) {
        --classic_;
        matchCost_[matchIndex] -= kClassicWeight;
    }

    if (ri == 0 || !schedule_->roundIndexExists[ri - 1]) {
        const int d = schedule_->distance(match.awayTeam, match.homeTeam);
        startHop_ -= d;
        matchCost_[matchIndex] -= kStartHopWeight * d;
    }
    if (ri + 1 >= indexCount_ || !schedule_->roundIndexExists[ri + 1]) {
        const int d = schedule_->distance(match.homeTeam, match.awayTeam);
        endHop_ -= d;
        matchCost_[matchIndex] -= kEndHopWeight * d;
    }

    --pairCnt_[pairRoundOffset(match.pairId, ri)];
    if (match.reversePairId >= 0) {
        if (ri > 0 && pairCnt_[pairRoundOffset(match.pairId, ri)] == 0) {
            repeat_ -= pairCnt_[pairRoundOffset(match.reversePairId, ri - 1)];
        }
        if (ri + 1 < indexCount_ && pairCnt_[pairRoundOffset(match.reversePairId, ri + 1)] > 0) {
            --repeat_;
        }
    }

    for (int other : bucket) {
        const Match& o = schedule_->matches[other];
        if (o.homeTeam == match.homeTeam || o.homeTeam == match.awayTeam ||
            o.awayTeam == match.homeTeam || o.awayTeam == match.awayTeam) {
            --teamConflict_;
        }
    }

    if (ri + 1 < indexCount_) {
        for (int other : roundMatches_[ri + 1]) {
            const Match& y = schedule_->matches[other];
            std::int64_t hop = 0;
            if (y.awayTeam == match.homeTeam) {
                const int d = schedule_->distance(match.homeTeam, y.homeTeam);
                homeAwayHop_ -= d;
                hop += kHomeAwayHopWeight * d;
            }
            if (y.awayTeam == match.awayTeam) {
                const int d = schedule_->distance(match.homeTeam, y.homeTeam);
                awayAwayHop_ -= d;
                hop += kAwayAwayHopWeight * d;
            }
            if (y.homeTeam == match.awayTeam) {
                const int d = schedule_->distance(match.homeTeam, match.awayTeam);
                awayHomeHop_ -= d;
                hop += kAwayHomeHopWeight * d;
            }
            matchCost_[matchIndex] -= hop;
            matchCost_[other] -= hop;
        }
    }
    if (ri > 0) {
        for (int other : roundMatches_[ri - 1]) {
            const Match& x = schedule_->matches[other];
            std::int64_t hop = 0;
            if (match.awayTeam == x.homeTeam) {
                const int d = schedule_->distance(x.homeTeam, match.homeTeam);
                homeAwayHop_ -= d;
                hop += kHomeAwayHopWeight * d;
            }
            if (match.awayTeam == x.awayTeam) {
                const int d = schedule_->distance(x.homeTeam, match.homeTeam);
                awayAwayHop_ -= d;
                hop += kAwayAwayHopWeight * d;
            }
            if (match.homeTeam == x.awayTeam) {
                const int d = schedule_->distance(x.homeTeam, x.awayTeam);
                awayHomeHop_ -= d;
                hop += kAwayHomeHopWeight * d;
            }
            matchCost_[matchIndex] -= hop;
            matchCost_[other] -= hop;
        }
    }
}

// Tournament selection on matchCost_. Ties keep the first draw, so an
// all-zero cost row degenerates to uniform random selection.
//
// While the solution is infeasible this declines to recommend (-1 = the
// engine's uniform fallback): travel guidance there pulls the search toward
// the expensive matches instead of the violated ones, and measurably delays
// — on the largest bench instance, prevents — reaching 0 hard.
int SportsLeagueIncrementalScoreCalculator::costliestMatch(std::mt19937_64& rng, int sample) const {
    const auto matchCount = static_cast<std::uint64_t>(matchCost_.size());
    if (matchCount == 0 || teamConflict_ + consecutive_ + repeat_ > 0) return -1;
    int best = static_cast<int>(rng() % matchCount);
    for (int i = 1; i < sample; ++i) {
        const int candidate = static_cast<int>(rng() % matchCount);
        if (matchCost_[static_cast<std::size_t>(candidate)] >
            matchCost_[static_cast<std::size_t>(best)]) {
            best = candidate;
        }
    }
    return best;
}

void SportsLeagueIncrementalScoreCalculator::before_assign(int matchIndex) {
    const int old = assign_[matchIndex];
    if (old >= 0) retract(matchIndex, old);  // unassigned: nothing to retract
    assign_[matchIndex] = -1;
}

void SportsLeagueIncrementalScoreCalculator::after_assign(int matchIndex) {
    const int now = schedule_->matches[matchIndex].round;  // the new value
    assign_[matchIndex] = now;
    if (now >= 0) insert(matchIndex, now);  // now unassigned: nothing to insert
}

Score SportsLeagueIncrementalScoreCalculator::score() {
    Score score;
    score.hard = -(kTeamConflictWeight * teamConflict_ + kConsecutiveWeight * consecutive_ +
                   kRepeatWeight * repeat_);
    // Not `0.0 - x` (GCC folds it into a negation: -0.0 for a zero total).
    score.soft = optimaru::without_negative_zero(-static_cast<double>(
            kStartHopWeight * startHop_ + kHomeAwayHopWeight * homeAwayHop_ +
            kAwayAwayHopWeight * awayAwayHop_ + kAwayHomeHopWeight * awayHomeHop_ +
            kEndHopWeight * endHop_ + kClassicWeight * classic_));
    return score;
}

}  // namespace sls
