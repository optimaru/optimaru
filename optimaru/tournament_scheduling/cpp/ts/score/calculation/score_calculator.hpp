#ifndef TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "ts/model/domain.hpp"

namespace ts {

// The full recompute: calculate_score, the final score of a default solve, and what the tests check
// the default assembly against. An unassigned assignment (team == -1) contributes nothing. At the
// default weights:
//
//   hard    teamConflictCost                 pairs of assignments of one team on one day, C(c, 2)
//   hard    teamUnavailabilityCost           unavailability facts whose (team, day) has an
//   assignment
//   medium  assignmentCountImbalanceCost     unfairness of the assignments per team, over teams
//   with any
//   soft    confrontationCountImbalanceCost  unfairness of the same-day meetings per pair of
//   different
//                                            teams, over pairs with any
//
// Unfairness is sqrt(sum(load^2) - sum(load)^2 / n), rounded to 6 significant digits (HALF_EVEN).
class ScoreCalculator {
public:
    // Calls validate() first, as Solver::solve() does.
    static Score score(TournamentSchedule& schedule);

    // Throws std::invalid_argument for a team or day index out of range (-1 is allowed for an
    // assignment's team), a repeated assignment id and a repeated team name.
    static void validate(const TournamentSchedule& schedule);

    static std::int64_t pairs(std::int64_t n) { return n * (n - 1) / 2; }

    // See optimaru::unfairness_from_aggregates (score/constraint/fairness.hpp).
    static double unfairnessFromAggregates(std::int64_t sumOfLoads, std::int64_t sumOfSquares,
                                           int itemCount);

    static double unfairness(const std::vector<std::int64_t>& loads);

private:
    // -(soft + medium * 1e6), with positive penalties. The same arithmetic as in the decomposed
    // calculator, so that ScoreChecks::Full compares equal doubles.
    static double combinedSoft(double mediumPenalty, double softPenalty) {
        const double soft = kMediumFold.to_engine(0, -mediumPenalty, -softPenalty).soft;
        return soft == 0.0 ? 0.0 : soft;  // normalize -0.0
    }
};

}  // namespace ts

#endif  // TS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
