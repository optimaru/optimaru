#ifndef FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "fcs/model/domain.hpp"

namespace fcs {

// Per-employee itinerary contribution: everything the pairwise constraints
// derive from one employee's set of assigned flights. Kept as raw counts;
// weights and signs are applied when the score is assembled.
struct ItineraryStats {
    std::int64_t conflictPairs = 0;       // flightConflictCost
    std::int64_t transferMismatches = 0;  // transferBetweenTwoFlightsCost
    std::int64_t firstNotHome = 0;        // firstAssignmentNotDepartingFromHomeCost
    std::int64_t lastNotHome = 0;         // lastAssignmentNotArrivingAtHomeCost
};

// One assignment as its employee's itinerary reads it: the flight's times and
// airports side by side, so a walk over an itinerary stays in one array.
struct Leg {
    Minutes departure;
    Minutes arrival;
    int departureAirport;
    int arrivalAirport;
    int assignment;  // index into FlightCrewSchedule::flightAssignments
};
// The order of an itinerary: by departure time, then assignment index.
inline bool operator<(const Leg& a, const Leg& b) {
    if (a.departure != b.departure) return a.departure < b.departure;
    return a.assignment < b.assignment;
}

// The flight-crew-scheduling score written out by hand: a full recompute. It
// gives the final score of a solve and calculate_score, and is the reference
// the default constraint assembly is checked against in the tests.
//
// Constraints (Score), the default assembly of fcs/constraints.hpp at
// the components' kDefaultWeight:
//   hard 1. requiredSkillCost   -100 per assignment whose employee lacks the
//                                    required skill
//   hard 2. flightConflictCost   -10 per same-employee pair of assignments
//                                    with time-overlapping flights
//                                    (aStart < bEnd && bStart < aEnd)
//   hard 3. transferBetweenTwoFlightsCost
//                                 -1 per same-employee departure-consecutive
//                                    pair whose first arrival airport differs
//                                    from the second departure airport.
//                                    "Consecutive" means: pair (a, b) with dep(a) <
//                                    dep(b) and no third assignment c of the
//                                    employee with dep(a) <= dep(c) < dep(b)
//                                    — so an `a` sharing its departure time
//                                    with another assignment never starts a
//                                    pair, while ties on b all count.
//   hard 4. employeeUnavailabilityCost
//                                -10 per assignment whose employee is
//                                    unavailable on any calendar day of the
//                                    flight ([depDate, arrDate] inclusive)
//   soft 5. firstAssignmentNotDepartingFromHomeCost
//                              -1000 per assignment with the employee's
//                                    earliest departure time (ties all
//                                    count) not departing from home
//   soft 6. lastAssignmentNotArrivingAtHomeCost
//                              -1000 per assignment with the employee's
//                                    latest departure time (ties all count)
//                                    not arriving at home
// Unassigned assignments (employee == -1) contribute nothing: the
// construction heuristic scores partially initialized solutions.
class ScoreCalculator {
public:
    static Score score(FlightCrewSchedule& schedule);

    // Interns skills into dense ids, flattens the employee skill sets and
    // unavailable days for O(1) lookup, and caches per-flight calendar days.
    // Idempotent (guarded by FlightCrewSchedule::prepared). Must run before
    // scoring; score/solve call it.
    static void prepare(FlightCrewSchedule& schedule);

    // --- shared building blocks (also used by the constraint components) --

    // Unary constraint predicates for one (assignment, employee) pairing.
    static bool missingRequiredSkill(const FlightCrewSchedule& schedule, int assignmentIndex,
                                     int employeeIndex);
    static bool unavailableEmployee(const FlightCrewSchedule& schedule, int assignmentIndex,
                                    int employeeIndex);

    static Leg legOf(const FlightCrewSchedule& schedule, int assignmentIndex);

    // Computes the pairwise stats of one itinerary, whose legs must already
    // be sorted. `home` is the employee's home airport. O(n^2) worst case
    // (n = the employee's assignment count, small in practice).
    static ItineraryStats itineraryStats(int home, const std::vector<Leg>& sorted);
};

}  // namespace fcs

#endif  // FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
