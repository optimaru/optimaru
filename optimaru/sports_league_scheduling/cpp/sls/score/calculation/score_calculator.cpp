#include "sls/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "sls/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace sls {

void ScoreCalculator::prepare(LeagueSchedule& schedule) {
    if (schedule.prepared) return;

    optimaru::require_unique_ids(schedule.teams, "team");
    optimaru::require_unique_ids(schedule.matches, "match");

    if (static_cast<long long>(schedule.teams.size()) *
                static_cast<long long>(schedule.teams.size()) >
        static_cast<long long>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("too many teams: the ordered team pairs must fit an int");
    }

    const int teamCount = schedule.teamCount();

    // Empty means all 0; otherwise the matrix must be teams x teams.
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

    // The dense numbers of the round indices (see Round in domain.hpp).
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
        // Written this way round, because `indices[i] - indices[i - 1]` could overflow.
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

    // An id per ordered (home, away) pair, and per match the id of its reversed pair.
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

Score ScoreCalculator::score(LeagueSchedule& schedule) {
    prepare(schedule);
    requireRoundsInRange(schedule);  // the rounds may be newer than prepare()
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
    return schedule.score;
}

}  // namespace sls
