#ifndef FCS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP
#define FCS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "fcs/model/domain.hpp"
#include "fcs/score/calculation/score_calculator.hpp"
#include "optimaru/score/calculation/objective.hpp"

namespace fcs {

// The flight-crew-scheduling implementation of the engine's
// optimaru::Objective: one hand-written incremental calculator for all
// six constraints.
//
// Every constraint is a function of ONE employee's itinerary (plus two unary
// terms), so a single variable change is O(delta): it only touches the old
// and the new employee of the changed assignment.
//   - unary (requiredSkillCost, employeeUnavailabilityCost): O(1) flat-table
//     lookups added/removed with the assignment.
//   - pairwise (flightConflictCost, transferBetweenTwoFlightsCost,
//     first/lastAssignmentNot...HomeCost): a per-employee
//     departure-sorted itinerary is maintained; when an assignment enters or
//     leaves an employee, that employee's ItineraryStats is recomputed from
//     the sorted list (O(n_e^2) worst case, n_e = that employee's assignment
//     count — a handful in practice) and the running totals take the diff.
//
// before_assign retracts the assignment's contribution while
// `employee` still holds the OLD value; after_assign inserts the NEW
// value. Unassigned assignments (employee == -1) contribute nothing, so the
// construction heuristic can score partially initialized solutions. The
// full-recompute reference is ScoreCalculator::score (checked in the
// tests and under ScoreChecks::ScoreChecks::Full).
class FlightCrewIncrementalScoreCalculator final : public optimaru::Objective<FlightCrewSchedule> {
public:
    void rebuild(FlightCrewSchedule& solution) override;
    void before_assign(int assignmentIndex) override;
    void after_assign(int assignmentIndex) override;
    Score score() override;

private:
    FlightCrewSchedule* schedule_ = nullptr;
    std::vector<int> assign_;  // employee per assignment (-1 == unassigned)

    // Departure-sorted assignment indices per employee, plus that employee's
    // cached pairwise stats.
    std::vector<std::vector<int>> byEmployee_;
    std::vector<ItineraryStats> stats_;

    // Running raw totals (all counted positive; the components' kDefaultWeight
    // and the signs are applied in score).
    std::int64_t missingSkill_ = 0;
    std::int64_t unavailable_ = 0;
    std::int64_t conflictPairs_ = 0;
    std::int64_t transfers_ = 0;
    std::int64_t firstNotHome_ = 0;
    std::int64_t lastNotHome_ = 0;

    void insert(int assignmentIndex, int employeeIndex);
    void retract(int assignmentIndex, int employeeIndex);
    void refreshEmployee(int employeeIndex);
};

}  // namespace fcs

#endif  // FCS_SCORE_CALCULATION_INCREMENTAL_CALCULATOR_HPP
