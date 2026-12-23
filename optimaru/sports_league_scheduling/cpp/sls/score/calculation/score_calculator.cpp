#include "sls/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "sls/constraints.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace sls {

void ScoreCalculator::prepare(LeagueSchedule& schedule) {
    if (schedule.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(schedule.teams, "team");
    optimaru::require_unique_ids(schedule.matches, "match");

    if (static_cast<long long>(schedule.teams.size()) *
                static_cast<long long>(schedule.teams.size()) >
        static_cast<long long>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("too many teams: the ordered team pairs must fit an int");
    }

    const int teamCount = schedule.teamCount();

    // Distance matrix: empty means "all zero" (handy for constraint tests);
    // anything else must be a full teamCount x teamCount matrix.
    if (schedule.distanceToTeam.empty()) {
        schedule.distanceToTeam.assign(teamCount, std::vector<int>(teamCount, 0));
    }
    if (static_cast<int>(schedule.distanceToTeam.size()) != teamCount) {
        throw std::invalid_argument("distanceToTeam must be a teamCount x teamCount matrix");
    }
    for (const std::vector<int>& row : schedule.distanceToTeam) {
        if (static_cast<int>(row.size()) != teamCount) {
            throw std::invalid_argument("distanceToTeam must be a teamCount x teamCount matrix");
        }
    }

    // Dense numbering of the round indices (see Round in domain.hpp): the
    // distinct indices in order, consecutive ones one apart and every gap one
    // unused number, plus the existence table over it (constraints probe
    // number - 1 / number + 1).
    std::vector<int> indices;
    indices.reserve(schedule.rounds.size());
    for (const Round& round : schedule.rounds) {
        if (round.index < 0) throw std::invalid_argument("round indices must be >= 0");
        indices.push_back(round.index);
    }
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    std::vector<int> denseOf(indices.size(), 0);
    for (std::size_t i = 1; i < indices.size(); ++i) {
        // Not `indices[i] - indices[i - 1] == 1`: the difference of two ints is
        // only safe to form this way round.
        denseOf[i] = denseOf[i - 1] + (indices[i - 1] == indices[i] - 1 ? 1 : 2);
    }
    schedule.maxRoundIndex = indices.empty() ? -1 : denseOf.back();
    schedule.roundIndexExists.assign(static_cast<std::size_t>(schedule.maxRoundIndex + 1), 0);
    schedule.denseRoundIndex.assign(schedule.rounds.size(), 0);
    for (std::size_t r = 0; r < schedule.rounds.size(); ++r) {
        const std::size_t at = static_cast<std::size_t>(
                std::lower_bound(indices.begin(), indices.end(), schedule.rounds[r].index) -
                indices.begin());
        schedule.denseRoundIndex[r] = denseOf[at];
        schedule.roundIndexExists[static_cast<std::size_t>(denseOf[at])] = 1;
    }

    // Intern the ordered (home, away) pairs of the matches into dense ids and
    // resolve each match's reversed pair (repeatMatchOnNextDayCost needs
    // "does a reversed fixture sit on the next round index").
    std::unordered_map<int, int> pairIds;
    auto keyOf = [teamCount](int home, int away) { return home * teamCount + away; };
    for (Match& match : schedule.matches) {
        if (match.homeTeam < 0 || match.homeTeam >= teamCount || match.awayTeam < 0 ||
            match.awayTeam >= teamCount) {
            throw std::invalid_argument("match team indices out of range");
        }
        const int key = keyOf(match.homeTeam, match.awayTeam);
        auto it = pairIds.find(key);
        if (it == pairIds.end()) {
            it = pairIds.emplace(key, static_cast<int>(pairIds.size())).first;
        }
        match.pairId = it->second;
    }
    for (Match& match : schedule.matches) {
        auto it = pairIds.find(keyOf(match.awayTeam, match.homeTeam));
        match.reversePairId = (it != pairIds.end()) ? it->second : -1;
    }
    schedule.pairCount = static_cast<int>(pairIds.size());

    requireRoundsInRange(schedule);
    schedule.prepared = true;
}

void ScoreCalculator::refresh(LeagueSchedule& schedule) {
    schedule.prepared = false;
    prepare(schedule);
}

void ScoreCalculator::requireRoundsInRange(const LeagueSchedule& schedule) {
    const int roundCount = schedule.roundCount();
    for (const Match& match : schedule.matches) {
        if (match.round < -1 || match.round >= roundCount) {
            throw std::invalid_argument("match " + match.id + ": round " +
                                        std::to_string(match.round) + " is out of range -1.." +
                                        std::to_string(roundCount - 1));
        }
    }
}

std::int64_t ScoreCalculator::runPenalty(const std::vector<int>& cnt) {
    std::int64_t penalty = 0;
    const int size = static_cast<int>(cnt.size());
    int length = 0;
    for (int i = 0; i < size; ++i) {
        if (cnt[i] > 0) {
            ++length;
        } else if (length > 0) {
            penalty += runCost(i - length, length);
            length = 0;
        }
    }
    if (length > 0) penalty += runCost(size - length, length);
    return penalty;
}

// The full recompute is the default assembly (sls/constraints.hpp), so the
// weighted totals read the same kDefaultWeight constants the components carry
// (kHardWeight / kSoftWeight check that each one is integral and on the level
// it is summed into).
std::int64_t Breakdown::hardTotal() const {
    return kHardWeight<TeamConflictCost> * teamConflictCost +
           kHardWeight<ConsecutiveHomeMatchesCost> * consecutiveHomeMatchesCost +
           kHardWeight<ConsecutiveAwayMatchesCost> * consecutiveAwayMatchesCost +
           kHardWeight<RepeatMatchOnNextDayCost> * repeatMatchOnNextDayCost;
}

std::int64_t Breakdown::softTotal() const {
    return kSoftWeight<StartToAwayHopCost> * startToAwayHopCost +
           kSoftWeight<HomeToAwayHopCost> * homeToAwayHopCost +
           kSoftWeight<AwayToAwayHopCost> * awayToAwayHopCost +
           kSoftWeight<AwayToHomeHopCost> * awayToHomeHopCost +
           kSoftWeight<AwayToEndHopCost> * awayToEndHopCost +
           kSoftWeight<WorkdayClassicMatchesCost> * workdayClassicMatchesCost;
}

Breakdown ScoreCalculator::computeBreakdown(LeagueSchedule& schedule) {
    prepare(schedule);
    requireRoundsInRange(schedule);  // the assignment may be newer than prepare
    Breakdown b;
    const int teamCount = schedule.teamCount();
    const int indexCount = schedule.maxRoundIndex + 1;

    // Assigned matches bucketed by round *index* (the constraint key).
    std::vector<std::vector<int>> roundMatches(indexCount);
    std::vector<int> homeCnt(static_cast<std::size_t>(teamCount) * indexCount, 0);
    std::vector<int> awayCnt(static_cast<std::size_t>(teamCount) * indexCount, 0);
    std::vector<int> pairCnt(static_cast<std::size_t>(schedule.pairCount) * indexCount, 0);

    for (int m = 0; m < schedule.matchCount(); ++m) {
        const Match& match = schedule.matches[m];
        if (match.round < 0) continue;  // unassigned: contributes nothing
        const int ri = schedule.roundIndexOf(match.round);
        roundMatches[ri].push_back(m);
        ++homeCnt[static_cast<std::size_t>(match.homeTeam) * indexCount + ri];
        ++awayCnt[static_cast<std::size_t>(match.awayTeam) * indexCount + ri];
        ++pairCnt[static_cast<std::size_t>(match.pairId) * indexCount + ri];

        // soft 5 + 9: first/last round-index hops.
        if (ri == 0 || !schedule.roundIndexExists[ri - 1])
            b.startToAwayHopCost += schedule.distance(match.awayTeam, match.homeTeam);
        if (ri == schedule.maxRoundIndex || !schedule.roundIndexExists[ri + 1])
            b.awayToEndHopCost += schedule.distance(match.homeTeam, match.awayTeam);

        // soft 10: classic matches outside weekends/holidays.
        if (match.classicMatch && !schedule.rounds[match.round].weekendOrHoliday)
            ++b.workdayClassicMatchesCost;
    }

    // hard 1: same-round pairs sharing at least one team (counted once even
    // when they share both).
    for (const std::vector<int>& bucket : roundMatches) {
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            const Match& a = schedule.matches[bucket[i]];
            for (std::size_t j = i + 1; j < bucket.size(); ++j) {
                const Match& c = schedule.matches[bucket[j]];
                if (a.homeTeam == c.homeTeam || a.homeTeam == c.awayTeam ||
                    a.awayTeam == c.homeTeam || a.awayTeam == c.awayTeam) {
                    ++b.teamConflictCost;
                }
            }
        }
    }

    // hard 2 + 3: consecutive home/away round-index runs per team.
    for (int t = 0; t < teamCount; ++t) {
        const std::size_t base = static_cast<std::size_t>(t) * indexCount;
        std::vector<int> home(homeCnt.begin() + base, homeCnt.begin() + base + indexCount);
        std::vector<int> away(awayCnt.begin() + base, awayCnt.begin() + base + indexCount);
        b.consecutiveHomeMatchesCost += runPenalty(home);
        b.consecutiveAwayMatchesCost += runPenalty(away);
    }

    // hard 4: reversed fixture on the next round index (once per match).
    for (const Match& match : schedule.matches) {
        if (match.round < 0 || match.reversePairId < 0) continue;
        const int ri = schedule.roundIndexOf(match.round);
        if (ri + 1 < indexCount &&
            pairCnt[static_cast<std::size_t>(match.reversePairId) * indexCount + ri + 1] > 0) {
            ++b.repeatMatchOnNextDayCost;
        }
    }

    // soft 6 + 7 + 8: hops between matches on consecutive round indices.
    for (int ri = 0; ri + 1 < indexCount; ++ri) {
        for (int mi : roundMatches[ri]) {
            const Match& m1 = schedule.matches[mi];
            for (int mj : roundMatches[ri + 1]) {
                const Match& m2 = schedule.matches[mj];
                if (m2.awayTeam == m1.homeTeam)
                    b.homeToAwayHopCost += schedule.distance(m1.homeTeam, m2.homeTeam);
                if (m2.awayTeam == m1.awayTeam)
                    b.awayToAwayHopCost += schedule.distance(m1.homeTeam, m2.homeTeam);
                if (m2.homeTeam == m1.awayTeam)
                    b.awayToHomeHopCost += schedule.distance(m1.homeTeam, m1.awayTeam);
            }
        }
    }

    return b;
}

Score ScoreCalculator::score(LeagueSchedule& schedule) {
    const Breakdown b = computeBreakdown(schedule);
    Score score;
    score.hard = -b.hardTotal();
    // Not `0.0 - x`: GCC folds that into a negation for an integer x, which
    // gives -0.0 for a zero total.
    score.soft = optimaru::without_negative_zero(-static_cast<double>(b.softTotal()));
    schedule.score = score;
    return score;
}

}  // namespace sls
