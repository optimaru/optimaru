// The default score counted from nothing, without the components. A constraint that is on by
// default has its term here too.
#ifndef SLS_TEST_REFERENCE_HPP
#define SLS_TEST_REFERENCE_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

#include "optimaru/score/levels.hpp"
#include "sls/constraints.hpp"
#include "sls/model/domain.hpp"
#include "sls/score/calculation/score_calculator.hpp"

namespace sls::reference {

// The raw total of every constraint, 0 or more.
struct Breakdown {
    std::int64_t teamConflictCost = 0;
    std::int64_t consecutiveHomeMatchesCost = 0;  // sum of run lengths >= 4
    std::int64_t consecutiveAwayMatchesCost = 0;  // sum of run lengths >= 4
    std::int64_t repeatMatchOnNextDayCost = 0;
    // In km, except the last.
    std::int64_t startToAwayHopCost = 0;
    std::int64_t homeToAwayHopCost = 0;
    std::int64_t awayToAwayHopCost = 0;
    std::int64_t awayToHomeHopCost = 0;
    std::int64_t awayToEndHopCost = 0;
    std::int64_t workdayClassicMatchesCost = 0;  // number of matches
};

// A component's default weight, which must be whole and on the level it is added to.
template <typename Component, optimaru::Level kLevel>
constexpr std::int64_t wholeWeight() {
    static_assert(Component::kDefaultLevel == kLevel, "summed into another level");
    constexpr auto weight = static_cast<std::int64_t>(Component::kDefaultWeight);
    static_assert(weight == Component::kDefaultWeight, "the weight is not whole");
    return weight;
}
template <typename Component>
constexpr std::int64_t kHardWeight = wholeWeight<Component, optimaru::Level::Hard>();
template <typename Component>
constexpr std::int64_t kSoftWeight = wholeWeight<Component, optimaru::Level::Soft>();

// The cost of one run of home (or away) rounds: its length, from 4 rounds on.
inline std::int64_t runCost(int length) { return length >= 4 ? length : 0; }

// The cost of one team's home (or away) side. `cnt` has the matches per round index; several on one
// index count once.
inline std::int64_t runPenalty(const std::vector<int>& cnt) {
    std::int64_t penalty = 0;
    const int size = static_cast<int>(cnt.size());
    int length = 0;
    for (int i = 0; i < size; ++i) {
        if (cnt[i] > 0) {
            ++length;
        } else if (length > 0) {
            penalty += runCost(length);
            length = 0;
        }
    }
    if (length > 0) penalty += runCost(length);
    return penalty;
}

inline std::int64_t hardTotal(const Breakdown& b) {
    return kHardWeight<TeamConflictCost> * b.teamConflictCost +
           kHardWeight<ConsecutiveHomeMatchesCost> * b.consecutiveHomeMatchesCost +
           kHardWeight<ConsecutiveAwayMatchesCost> * b.consecutiveAwayMatchesCost +
           kHardWeight<RepeatMatchOnNextDayCost> * b.repeatMatchOnNextDayCost;
}

inline std::int64_t softTotal(const Breakdown& b) {
    return kSoftWeight<StartToAwayHopCost> * b.startToAwayHopCost +
           kSoftWeight<HomeToAwayHopCost> * b.homeToAwayHopCost +
           kSoftWeight<AwayToAwayHopCost> * b.awayToAwayHopCost +
           kSoftWeight<AwayToHomeHopCost> * b.awayToHomeHopCost +
           kSoftWeight<AwayToEndHopCost> * b.awayToEndHopCost +
           kSoftWeight<WorkdayClassicMatchesCost> * b.workdayClassicMatchesCost;
}

inline Breakdown count(LeagueSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    Breakdown b;
    const int teamCount = schedule.teamCount();
    const int indexCount = schedule.maxRoundIndex + 1;

    // The assigned matches per round index.
    std::vector<std::vector<int>> roundMatches(indexCount);
    std::vector<int> homeCnt(static_cast<std::size_t>(teamCount) * indexCount, 0);
    std::vector<int> awayCnt(static_cast<std::size_t>(teamCount) * indexCount, 0);
    std::vector<int> pairCnt(static_cast<std::size_t>(schedule.pairCount) * indexCount, 0);

    for (int m = 0; m < schedule.matchCount(); ++m) {
        const Match& match = schedule.matches[m];
        if (match.round < 0) continue;
        const int ri = schedule.roundIndexOf(match.round);
        roundMatches[ri].push_back(m);
        ++homeCnt[static_cast<std::size_t>(match.homeTeam) * indexCount + ri];
        ++awayCnt[static_cast<std::size_t>(match.awayTeam) * indexCount + ri];
        ++pairCnt[static_cast<std::size_t>(match.pairId) * indexCount + ri];

        if (ri == 0 || !schedule.roundIndexExists[ri - 1])
            b.startToAwayHopCost += schedule.distance(match.awayTeam, match.homeTeam);
        if (ri == schedule.maxRoundIndex || !schedule.roundIndexExists[ri + 1])
            b.awayToEndHopCost += schedule.distance(match.homeTeam, match.awayTeam);

        if (match.classicMatch && !schedule.rounds[match.round].weekendOrHoliday)
            ++b.workdayClassicMatchesCost;
    }

    // A pair that shares both teams counts once.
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

    for (int t = 0; t < teamCount; ++t) {
        const std::size_t base = static_cast<std::size_t>(t) * indexCount;
        std::vector<int> home(homeCnt.begin() + base, homeCnt.begin() + base + indexCount);
        std::vector<int> away(awayCnt.begin() + base, awayCnt.begin() + base + indexCount);
        b.consecutiveHomeMatchesCost += runPenalty(home);
        b.consecutiveAwayMatchesCost += runPenalty(away);
    }

    for (const Match& match : schedule.matches) {
        if (match.round < 0 || match.reversePairId < 0) continue;
        const int ri = schedule.roundIndexOf(match.round);
        if (ri + 1 < indexCount &&
            pairCnt[static_cast<std::size_t>(match.reversePairId) * indexCount + ri + 1] > 0) {
            ++b.repeatMatchOnNextDayCost;
        }
    }

    // Hops between matches on consecutive round indices.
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

inline Score score(LeagueSchedule& schedule) {
    const Breakdown b = count(schedule);
    Score score;
    score.hard = -hardTotal(b);
    score.soft = optimaru::without_negative_zero(-static_cast<double>(softTotal(b)));
    return score;
}

}  // namespace sls::reference

#endif  // SLS_TEST_REFERENCE_HPP
