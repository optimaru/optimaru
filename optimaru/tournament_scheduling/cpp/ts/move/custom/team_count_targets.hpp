#ifndef TS_MOVE_CUSTOM_TEAM_COUNT_TARGETS_HPP
#define TS_MOVE_CUSTOM_TEAM_COUNT_TARGETS_HPP

// The loaded-team counts TeamCountMove (solver.cpp) steers toward, in a header
// so that a move of a build's own (docs/build-extensions.md, "A build's own moves")
// can rank and draw them as the use case's move does: idealPenaltyFor, the
// lower bound of a count; teamCountTargets, every reachable count with its
// bound, best first; and drawTeamCountTarget, the move's best-first pick
// among the counts that beat the current one.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "ts/model/domain.hpp"
#include "ts/score/calculation/score_calculator.hpp"

namespace ts {

// The theoretical best engine soft penalty of a schedule that loads exactly
// n teams, assuming a hard-feasible layout: both levels are
// LoadBalance::unfairness values whose minimum over integer loads is
// sqrt(r * (k - r) / k) with r = total mod k over k bins. The medium level
// spreads `assignmentCount` over n teams; the soft level spreads the
// instance's confrontations — sum of C(assignments on a day, 2), the count
// reached when no team plays twice a day — over C(n, 2) team pairs. It is
// only a lower bound (unavailability may put it out of reach), which is
// exactly what it is used for: ordering which drains are worth proposing.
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

// The loaded-team counts a schedule may take and their bounds.
struct TeamCountTargets {
    // Loaded-team count (0..teamCount) -> idealPenaltyFor it; 0 below minTeams.
    std::vector<double> idealPenalty;
    // The counts minTeams..teamCount, the best ideal first (ties: fewer teams first).
    std::vector<int> order;
};

// Every count from minTeams to teamCount with its idealPenaltyFor, ranked
// best first by a stable sort.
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

// TeamCountMove's pick: among the counts of `order` whose ideal beats the
// one of `loaded` (collected into `candidates`, best first), the best with
// probability 1/2, the next with 1/4, and so on, the last taking what is
// left: the best target dominates while the rest stay reachable (the best
// may be unreachable under the instance's unavailability pattern). -1, and
// no draw, when no count beats `loaded`.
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
