#ifndef SLS_DOMAIN_HPP
#define SLS_DOMAIN_HPP

#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace sls {

// The engine's own score, without a medium level: hard counts violations, soft is km and penalties,
// all whole numbers at the default weights.
using Score = optimaru::Score;

// The distances are in LeagueSchedule::distanceToTeam, by team position.
struct Team {
    std::string id;
    std::string name;
};

// `index` is the round number: the constraints compare indices ("same", "next", "none before"),
// never positions in the rounds list. Indices are >= 0, usually 0..N-1, and may have gaps.
//
// The calculators use a dense number instead (LeagueSchedule::roundIndexOf): consecutive indices
// get consecutive numbers and a gap of any width one unused number. So the tables stay within 2 x
// the round count, even when the indices are dates written as numbers.
struct Round {
    int index = 0;
    // Classic matches prefer these rounds.
    bool weekendOrHoliday = false;
};

// Teams are positions in LeagueSchedule::teams. `round`, the decision, is a position in
// LeagueSchedule::rounds.
struct Match {
    std::string id;
    int homeTeam = -1;
    int awayTeam = -1;
    // For example a derby: belongs on a weekend or holiday.
    bool classicMatch = false;

    int round = -1;  // the decision (-1 = unassigned)

    // Filled by ScoreCalculator::prepare: ids of the (home, away) pair and of the reversed pair (-1
    // when no match has it), for repeatMatchOnNextDayCost. Last, so that shorter brace initializers
    // compile.
    int pairId = -1;
    int reversePairId = -1;
};

// The problem and its solution.
struct LeagueSchedule {
    std::vector<Team> teams;
    std::vector<Round> rounds;
    std::vector<Match> matches;

    // [from][to] in km; the two directions may differ. An empty matrix means all 0 (prepare() fills
    // it).
    std::vector<std::vector<int>> distanceToTeam;

    Score score;

    // Set by ScoreCalculator::prepare. After a change of teams, rounds, matches or distances call
    // ScoreCalculator::refresh, as Solver::solve and the Python entry points do: an unprepared
    // match has pairId -1, which the calculators index with.
    bool prepared = false;

    // Filled by ScoreCalculator::prepare, by the dense number of a round (see Round):
    int maxRoundIndex = -1;  // the largest dense number; -1 without rounds
    int pairCount = 0;
    // Whether a round has this dense number.
    std::vector<char> roundIndexExists;
    // The dense number per round position.
    std::vector<int> denseRoundIndex;

    int teamCount() const { return static_cast<int>(teams.size()); }
    int roundCount() const { return static_cast<int>(rounds.size()); }
    int matchCount() const { return static_cast<int>(matches.size()); }
    int distance(int fromTeam, int toTeam) const { return distanceToTeam[fromTeam][toTeam]; }
    // The dense number of a round position; needs prepare().
    int roundIndexOf(int roundPosition) const {
        return denseRoundIndex[static_cast<std::size_t>(roundPosition)];
    }
};

}  // namespace sls

// Entities are matches, the variable is Match::round, the values are the positions in the rounds
// list.
template <>
struct optimaru::SolutionTraits<sls::LeagueSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const sls::LeagueSchedule& s) {
        return static_cast<int>(s.matches.size());
    }
    static int value_count(const sls::LeagueSchedule& s) {
        return static_cast<int>(s.rounds.size());
    }
    static int value_of(const sls::LeagueSchedule& s, int matchIndex) {
        return s.matches[matchIndex].round;
    }
    static void assign(sls::LeagueSchedule& s, int matchIndex, int round) {
        s.matches[matchIndex].round = round;
    }
};

#endif  // SLS_DOMAIN_HPP
