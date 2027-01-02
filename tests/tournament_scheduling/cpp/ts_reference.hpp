#ifndef TS_TEST_REFERENCE_HPP
#define TS_TEST_REFERENCE_HPP

// The default score of a tournament schedule by hand, without the components: the tests compare the
// default assembly with it. A constraint that gets a default weight needs its term here.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "ts/constraints.hpp"
#include "ts/model/domain.hpp"

namespace ts::reference {

// sqrt(sum(load^2) - sum(load)^2 / n) over the loads that are not 0, to 6 significant digits.
inline double unfairness(const std::vector<std::int64_t>& loads) {
    std::int64_t sum = 0, sumSq = 0;
    int n = 0;
    for (std::int64_t load : loads) {
        if (load == 0) continue;
        sum += load;
        sumSq += load * load;
        ++n;
    }
    if (n == 0) return 0.0;
    const double root = std::sqrt(static_cast<double>(n * sumSq - sum * sum) / n);
    char text[32];
    std::snprintf(text, sizeof text, "%.5e", root);
    return std::strtod(text, nullptr);
}

inline Score score(const TournamentSchedule& schedule) {
    const int teamCount = schedule.teamCount();
    const int dayCount = schedule.dayCount();

    // Assignments per (team, day) and per team.
    std::vector<std::int64_t> cellCnt(static_cast<std::size_t>(teamCount) * dayCount, 0);
    std::vector<std::int64_t> teamLoad(teamCount, 0);
    for (const TeamAssignment& assignment : schedule.teamAssignments) {
        if (assignment.team < 0) continue;  // unassigned contributes nothing
        ++cellCnt[static_cast<std::size_t>(assignment.team) * dayCount + assignment.day];
        ++teamLoad[assignment.team];
    }

    // teamConflictCost: C(c, 2) per cell.
    std::int64_t teamConflicts = 0;
    for (std::int64_t c : cellCnt) teamConflicts += c * (c - 1) / 2;

    // teamUnavailabilityCost: one per fact whose cell is in use.
    std::int64_t unavailableHits = 0;
    for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties) {
        if (cellCnt[static_cast<std::size_t>(penalty.team) * dayCount + penalty.day] > 0)
            ++unavailableHits;
    }

    // confrontationCountImbalanceCost: every pair of assignments of two different teams on a day is
    // one confrontation.
    std::vector<std::int64_t> confrontations;
    for (int t1 = 0; t1 < teamCount; ++t1) {
        for (int t2 = t1 + 1; t2 < teamCount; ++t2) {
            std::int64_t met = 0;
            for (int d = 0; d < dayCount; ++d) {
                met += cellCnt[static_cast<std::size_t>(t1) * dayCount + d] *
                       cellCnt[static_cast<std::size_t>(t2) * dayCount + d];
            }
            confrontations.push_back(met);
        }
    }

    Score score;
    score.hard =
            -(static_cast<std::int64_t>(TeamConflictCost::kDefaultWeight) * teamConflicts +
              static_cast<std::int64_t>(TeamUnavailabilityCost::kDefaultWeight) * unavailableHits);
    const double medium = AssignmentCountImbalanceCost::kDefaultWeight * unfairness(teamLoad);
    const double soft =
            ConfrontationCountImbalanceCost::kDefaultWeight * unfairness(confrontations);
    score.soft = -(medium * kMediumScale + soft);
    return score;
}

}  // namespace ts::reference

#endif  // TS_TEST_REFERENCE_HPP
