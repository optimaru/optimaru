#ifndef TS_MOVE_CUSTOM_TEAM_COUNT_TARGETS_HPP
#define TS_MOVE_CUSTOM_TEAM_COUNT_TARGETS_HPP

// The numbers of loaded teams TeamCountMove (team_count_move.hpp) steers toward. A header of its
// own, so that a build's own move (docs/build-extensions.md) can use them too.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "ts/model/domain.hpp"
#include "ts/score/calculation/score_calculator.hpp"

namespace ts {

// A lower bound of the engine's soft penalty when exactly n teams are loaded and hard is 0. The
// unfairness of `total` spread over k bins is at least sqrt(r * (k - r) / k), r = total mod k.
// Medium spreads `assignmentCount` over the n teams, soft the confrontations (the sum of
// C(assignments on a day, 2)) over the C(n, 2) pairs. Unavailable days may put it out of reach; it
// only ranks the targets.
inline double idealPenaltyFor(int loadedTeams, std::int64_t assignmentCount,
                              std::int64_t confrontations) {
    const auto minUnfairness = [](std::int64_t total, std::int64_t bins) {
        if (bins <= 0) return 0.0;
        const std::int64_t rest = total % bins;
        return std::sqrt(static_cast<double>(rest * (bins - rest)) / static_cast<double>(bins));
    };
    return minUnfairness(assignmentCount, loadedTeams) * kMediumScale +
           minUnfairness(confrontations, ScoreCalculator::pairs(loadedTeams));
}

struct TeamCountTargets {
    // By number of loaded teams (0..teamCount); 0 below minTeams.
    std::vector<double> idealPenalty;
    // minTeams..teamCount, the lowest bound first (ties: fewer teams first).
    std::vector<int> order;
};

// Every count from minTeams to teamCount with its bound, ranked.
inline TeamCountTargets teamCountTargets(int minTeams, int teamCount, std::int64_t assignmentCount,
                                         std::int64_t confrontations) {
    TeamCountTargets targets;
    targets.idealPenalty.assign(static_cast<std::size_t>(teamCount) + 1, 0.0);
    for (int n = minTeams; n <= teamCount; ++n) {
        targets.idealPenalty[n] = idealPenaltyFor(n, assignmentCount, confrontations);
        targets.order.push_back(n);
    }
    const std::vector<double>& ideal = targets.idealPenalty;
    std::stable_sort(targets.order.begin(), targets.order.end(),
                     [&ideal](int a, int b) { return ideal[a] < ideal[b]; });
    return targets;
}

// Among the counts of `order` with a lower bound than `loaded` has (collected in `candidates`), the
// best with probability 1/2, the next with 1/4 and so on, the last with what is left: the best one
// may be out of reach. -1, without a draw, when there is none.
inline int drawTeamCountTarget(const std::vector<int>& order,
                               const std::vector<double>& idealPenalty, int loaded,
                               std::mt19937_64& rng, std::vector<int>& candidates) {
    candidates.clear();
    for (int n : order) {
        if (n != loaded && idealPenalty[n] < idealPenalty[loaded]) candidates.push_back(n);
    }
    if (candidates.empty()) return -1;
    std::size_t pick = 0;
    while (pick + 1 < candidates.size() && (rng() & 1U) == 0U) ++pick;
    return candidates[pick];
}

}  // namespace ts

#endif  // TS_MOVE_CUSTOM_TEAM_COUNT_TARGETS_HPP
