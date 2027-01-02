// The default score counted from nothing, without the components. A constraint that is on by
// default has its term here too.
#ifndef FCS_TEST_REFERENCE_HPP
#define FCS_TEST_REFERENCE_HPP

#include <algorithm>
#include <cstdint>
#include <vector>

#include "fcs/constraints.hpp"
#include "fcs/model/domain.hpp"
#include "fcs/score/calculation/score_calculator.hpp"

namespace fcs::reference {

// The components' own weights. The checks below fail to compile when a constraint leaves the level
// it is summed into here.
constexpr auto kRequiredSkillWeight = static_cast<std::int64_t>(RequiredSkillCost::kDefaultWeight);
constexpr auto kFlightConflictWeight =
        static_cast<std::int64_t>(FlightConflictCost::kDefaultWeight);
constexpr auto kTransferWeight =
        static_cast<std::int64_t>(TransferBetweenTwoFlightsCost::kDefaultWeight);
constexpr auto kUnavailabilityWeight =
        static_cast<std::int64_t>(EmployeeUnavailabilityCost::kDefaultWeight);
constexpr double kFirstNotHomeWeight = FirstAssignmentNotDepartingFromHomeCost::kDefaultWeight;
constexpr double kLastNotHomeWeight = LastAssignmentNotArrivingAtHomeCost::kDefaultWeight;

static_assert(kRequiredSkillWeight == RequiredSkillCost::kDefaultWeight &&
                      kFlightConflictWeight == FlightConflictCost::kDefaultWeight &&
                      kTransferWeight == TransferBetweenTwoFlightsCost::kDefaultWeight &&
                      kUnavailabilityWeight == EmployeeUnavailabilityCost::kDefaultWeight,
              "the reference assumes integral hard weights");
static_assert(RequiredSkillCost::kDefaultLevel == optimaru::Level::Hard &&
                      FlightConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      TransferBetweenTwoFlightsCost::kDefaultLevel == optimaru::Level::Hard &&
                      EmployeeUnavailabilityCost::kDefaultLevel == optimaru::Level::Hard &&
                      FirstAssignmentNotDepartingFromHomeCost::kDefaultLevel ==
                              optimaru::Level::Soft &&
                      LastAssignmentNotArrivingAtHomeCost::kDefaultLevel == optimaru::Level::Soft,
              "the reference assumes the component levels");

inline bool missingRequiredSkill(const FlightCrewSchedule& schedule, int assignmentIndex,
                                 int employeeIndex) {
    const int skillId = schedule.flightAssignments[assignmentIndex].requiredSkillId;
    return skillId >= 0 && !schedule.employeeHasSkill(employeeIndex, skillId);
}

inline bool unavailableEmployee(const FlightCrewSchedule& schedule, int assignmentIndex,
                                int employeeIndex) {
    const int flight = schedule.flightAssignments[assignmentIndex].flight;
    const DayIndex first = schedule.flightDepDay[flight];
    const DayIndex last = schedule.flightArrDay[flight];
    for (DayIndex day = first; day <= last; ++day) {
        if (schedule.employeeUnavailableOn(employeeIndex, day)) return true;
    }
    return false;
}

inline Leg legOf(const FlightCrewSchedule& schedule, int assignmentIndex) {
    return {schedule.departureOf(assignmentIndex), schedule.arrivalOf(assignmentIndex),
            schedule.departureAirportOf(assignmentIndex),
            schedule.arrivalAirportOf(assignmentIndex), assignmentIndex};
}

inline ItineraryStats itineraryStats(int home, const std::vector<Leg>& sorted) {
    ItineraryStats stats;
    const int n = static_cast<int>(sorted.size());
    if (n == 0) return stats;

    // flightConflictCost. Sorted by departure, so the inner loop ends at the first flight that
    // departs after this one's arrival.
    for (int i = 0; i < n; ++i) {
        const Minutes arrI = sorted[i].arrival;
        const Minutes depI = sorted[i].departure;
        for (int j = i + 1; j < n; ++j) {
            const Minutes depJ = sorted[j].departure;
            if (depJ >= arrI) break;  // departures only grow from here
            if (depI < sorted[j].arrival) ++stats.conflictPairs;
        }
    }

    // The groups of equal departure time: [groupStart, groupEnd).
    int groupStart = 0;
    int prevGroupStart = -1;  // previous group's bounds
    int prevGroupEnd = -1;
    while (groupStart < n) {
        const Minutes dep = sorted[groupStart].departure;
        int groupEnd = groupStart + 1;
        while (groupEnd < n && sorted[groupEnd].departure == dep) ++groupEnd;

        // transferBetweenTwoFlightsCost: (a, b) is a pair when a is alone on its departure time and
        // b is in the next group.
        if (prevGroupStart >= 0 && prevGroupEnd - prevGroupStart == 1) {
            const Leg& a = sorted[prevGroupStart];
            const int arrAirport = a.arrivalAirport;
            for (int k = groupStart; k < groupEnd; ++k) {
                if (sorted[k].departureAirport != arrAirport) ++stats.transferMismatches;
            }
        }

        // firstAssignmentNotDepartingFromHomeCost: every member of the first group counts.
        if (groupStart == 0) {
            for (int k = groupStart; k < groupEnd; ++k) {
                if (sorted[k].departureAirport != home) ++stats.firstNotHome;
            }
        }
        // lastAssignmentNotArrivingAtHomeCost: every member of the last group counts.
        if (groupEnd == n) {
            for (int k = groupStart; k < groupEnd; ++k) {
                if (sorted[k].arrivalAirport != home) ++stats.lastNotHome;
            }
        }

        prevGroupStart = groupStart;
        prevGroupEnd = groupEnd;
        groupStart = groupEnd;
    }
    return stats;
}

inline Score score(FlightCrewSchedule& schedule) {
    ScoreCalculator::prepare(schedule);

    std::int64_t missingSkill = 0;
    std::int64_t unavailable = 0;
    std::vector<std::vector<Leg>> byEmployee(schedule.employees.size());
    for (int i = 0; i < static_cast<int>(schedule.flightAssignments.size()); ++i) {
        const int employee = schedule.flightAssignments[i].employee;
        if (employee < 0) continue;  // unassigned contributes nothing
        if (missingRequiredSkill(schedule, i, employee)) ++missingSkill;
        if (unavailableEmployee(schedule, i, employee)) ++unavailable;
        byEmployee[employee].push_back(legOf(schedule, i));
    }

    std::int64_t conflictPairs = 0;
    std::int64_t transfers = 0;
    std::int64_t firstNotHome = 0;
    std::int64_t lastNotHome = 0;
    for (int e = 0; e < static_cast<int>(byEmployee.size()); ++e) {
        if (byEmployee[e].empty()) continue;
        std::sort(byEmployee[e].begin(), byEmployee[e].end());
        const ItineraryStats stats =
                itineraryStats(schedule.employees[e].homeAirport, byEmployee[e]);
        conflictPairs += stats.conflictPairs;
        transfers += stats.transferMismatches;
        firstNotHome += stats.firstNotHome;
        lastNotHome += stats.lastNotHome;
    }

    Score score;
    score.hard = -(kRequiredSkillWeight * missingSkill + kFlightConflictWeight * conflictPairs +
                   kTransferWeight * transfers + kUnavailabilityWeight * unavailable);
    score.soft = -(kFirstNotHomeWeight * static_cast<double>(firstNotHome) +
                   kLastNotHomeWeight * static_cast<double>(lastNotHome));
    if (score.soft == 0.0) score.soft = 0.0;  // normalize -0.0
    return score;
}

}  // namespace fcs::reference

#endif  // FCS_TEST_REFERENCE_HPP
