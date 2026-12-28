#ifndef FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
#define FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP

#include <cstdint>
#include <vector>

#include "fcs/model/domain.hpp"

namespace fcs {

// The raw counts of one employee's itinerary, before weights and signs.
struct ItineraryStats {
    std::int64_t conflictPairs = 0;       // flightConflictCost
    std::int64_t transferMismatches = 0;  // transferBetweenTwoFlightsCost
    std::int64_t firstNotHome = 0;        // firstAssignmentNotDepartingFromHomeCost
    std::int64_t lastNotHome = 0;         // lastAssignmentNotArrivingAtHomeCost
};

// One assignment with its flight's times and airports, so that a walk over an itinerary stays in
// one array.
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

// The full recompute: the final score of a default solve, and what the tests check the default
// assembly against. Unassigned assignments (employee == -1) contribute nothing.
//
//   requiredSkillCost            assignments whose employee lacks the skill
//   flightConflictCost           pairs of one employee's flights that overlap
//                                (aStart < bEnd && bStart < aEnd)
//   transferBetweenTwoFlightsCost
//                                consecutive pairs (a, b) of one employee where a
//                                lands at another airport than b leaves from
//   employeeUnavailabilityCost   assignments on an unavailable day of the employee,
//                                departure to arrival date inclusive
//   firstAssignmentNotDepartingFromHomeCost
//                                assignments at the employee's earliest departure
//                                time that do not leave from home
//   lastAssignmentNotArrivingAtHomeCost
//                                assignments at the employee's latest departure
//                                time that do not land at home
//
// (a, b) is consecutive when dep(a) < dep(b) and no third assignment c of the employee has dep(a)
// <= dep(c) < dep(b): an `a` that shares its departure time starts no pair, while every tied b
// counts.
class ScoreCalculator {
public:
    static Score score(FlightCrewSchedule& schedule);

    // Checks the schedule and fills its lookup tables (skill ids, unavailable days, days per
    // flight). Does nothing on a prepared schedule. Needed before scoring; score() and solve() call
    // it.
    static void prepare(FlightCrewSchedule& schedule);

    // Shared with the constraint components.

    static bool missingRequiredSkill(const FlightCrewSchedule& schedule, int assignmentIndex,
                                     int employeeIndex);
    static bool unavailableEmployee(const FlightCrewSchedule& schedule, int assignmentIndex,
                                    int employeeIndex);

    static Leg legOf(const FlightCrewSchedule& schedule, int assignmentIndex);

    // The stats of one itinerary; `sorted` must be in itinerary order and `home` is the employee's
    // home airport. O(n^2) in the worst case, for the few assignments of one employee.
    static ItineraryStats itineraryStats(int home, const std::vector<Leg>& sorted);
};

}  // namespace fcs

#endif  // FCS_SCORE_CALCULATION_SCORE_CALCULATOR_HPP
