#include "fcs/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "fcs/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "optimaru/utils/value_range.hpp"

namespace fcs {

namespace {

// The full recompute is the default assembly (fcs/constraints.hpp), so it
// reads the constants the components carry, and the checks below fail to
// compile when one leaves the level it is summed into here. The hard weights
// are integral, so the hard level is computed exactly, in int64; the soft
// weights stay doubles.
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
              "the full recompute assumes integral hard weights");
static_assert(RequiredSkillCost::kDefaultLevel == optimaru::Level::Hard &&
                      FlightConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      TransferBetweenTwoFlightsCost::kDefaultLevel == optimaru::Level::Hard &&
                      EmployeeUnavailabilityCost::kDefaultLevel == optimaru::Level::Hard &&
                      FirstAssignmentNotDepartingFromHomeCost::kDefaultLevel ==
                              optimaru::Level::Soft &&
                      LastAssignmentNotArrivingAtHomeCost::kDefaultLevel == optimaru::Level::Soft,
              "the full recompute assumes the component levels");

}  // namespace

void ScoreCalculator::prepare(FlightCrewSchedule& schedule) {
    if (schedule.prepared) return;

    // Results are read by id, so every id names one thing.
    optimaru::require_unique_ids(schedule.employees, "employee");
    optimaru::require_unique_ids(schedule.flightAssignments, "flight assignment");
    optimaru::require_values_in_range(schedule.flightAssignments, &FlightAssignment::employee,
                                      static_cast<int>(schedule.employees.size()),
                                      "flight assignment", "employee");

    // A flight that arrives before it departs has no interval to overlap and no
    // day to be unavailable on: every check on it would pass silently.
    for (const Flight& flight : schedule.flights) {
        if (flight.arrivalUTC < flight.departureUTC) {
            throw std::invalid_argument("flight " + flight.flightNumber +
                                        ": arrival is before departure");
        }
    }

    // Intern skills: employee skill sets first, then required skills (any
    // required skill nobody holds still gets an ID and never matches).
    std::unordered_map<std::string, int> skillIds;
    const auto internSkill = [&](const std::string& skill) {
        auto [it, inserted] = skillIds.emplace(skill, static_cast<int>(skillIds.size()));
        return it->second;
    };
    for (const Employee& employee : schedule.employees) {
        for (const std::string& skill : employee.skills) internSkill(skill);
    }
    // An empty required skill (the default) asks for none: id -1, never missing.
    for (FlightAssignment& assignment : schedule.flightAssignments) {
        assignment.requiredSkillId =
                assignment.requiredSkill.empty() ? -1 : internSkill(assignment.requiredSkill);
    }
    schedule.skillCount = static_cast<int>(skillIds.size());

    const std::size_t employeeCount = schedule.employees.size();
    schedule.employeeSkillFlat.assign(employeeCount * schedule.skillCount, 0);
    for (std::size_t e = 0; e < employeeCount; ++e) {
        for (const std::string& skill : schedule.employees[e].skills) {
            schedule.employeeSkillFlat[e * schedule.skillCount + skillIds.at(skill)] = 1;
        }
    }

    // Per-flight calendar days + the day window they span.
    const std::size_t flightCount = schedule.flights.size();
    schedule.flightDepDay.resize(flightCount);
    schedule.flightArrDay.resize(flightCount);
    DayIndex minDay = 0;
    DayIndex maxDay = -1;
    for (std::size_t f = 0; f < flightCount; ++f) {
        const DayIndex dep = dayOf(schedule.flights[f].departureUTC);
        const DayIndex arr = dayOf(schedule.flights[f].arrivalUTC);
        schedule.flightDepDay[f] = dep;
        schedule.flightArrDay[f] = arr;
        if (maxDay < minDay) {
            minDay = dep;
            maxDay = arr;
        } else {
            minDay = std::min(minDay, dep);
            maxDay = std::max(maxDay, arr);
        }
    }
    schedule.minDay = minDay;
    schedule.dayCount = maxDay < minDay ? 0 : static_cast<int>(maxDay - minDay + 1);

    // Flatten unavailability over the flight-day window (days outside it can
    // never intersect a flight).
    schedule.employeeUnavailableFlat.assign(employeeCount * schedule.dayCount, 0);
    for (std::size_t e = 0; e < employeeCount; ++e) {
        for (const DayIndex day : schedule.employees[e].unavailableDays) {
            if (day < schedule.minDay || day >= schedule.minDay + schedule.dayCount) continue;
            schedule.employeeUnavailableFlat[e * schedule.dayCount +
                                             static_cast<std::size_t>(day - schedule.minDay)] = 1;
        }
    }

    schedule.prepared = true;
}

bool ScoreCalculator::missingRequiredSkill(const FlightCrewSchedule& schedule, int assignmentIndex,
                                           int employeeIndex) {
    const int skillId = schedule.flightAssignments[assignmentIndex].requiredSkillId;
    return skillId >= 0 && !schedule.employeeHasSkill(employeeIndex, skillId);
}

bool ScoreCalculator::unavailableEmployee(const FlightCrewSchedule& schedule, int assignmentIndex,
                                          int employeeIndex) {
    const int flight = schedule.flightAssignments[assignmentIndex].flight;
    const DayIndex first = schedule.flightDepDay[flight];
    const DayIndex last = schedule.flightArrDay[flight];
    for (DayIndex day = first; day <= last; ++day) {
        if (schedule.employeeUnavailableOn(employeeIndex, day)) return true;
    }
    return false;
}

Leg ScoreCalculator::legOf(const FlightCrewSchedule& schedule, int assignmentIndex) {
    return {schedule.departureOf(assignmentIndex), schedule.arrivalOf(assignmentIndex),
            schedule.departureAirportOf(assignmentIndex),
            schedule.arrivalAirportOf(assignmentIndex), assignmentIndex};
}

ItineraryStats ScoreCalculator::itineraryStats(int home, const std::vector<Leg>& sorted) {
    ItineraryStats stats;
    const int n = static_cast<int>(sorted.size());
    if (n == 0) return stats;

    // hard 2: flightConflictCost — overlapping pairs. Sorted by departure, so
    // the inner loop stops at the first non-overlapping departure.
    for (int i = 0; i < n; ++i) {
        const Minutes arrI = sorted[i].arrival;
        const Minutes depI = sorted[i].departure;
        for (int j = i + 1; j < n; ++j) {
            const Minutes depJ = sorted[j].departure;
            if (depJ >= arrI) break;  // departures only grow from here
            if (depI < sorted[j].arrival) ++stats.conflictPairs;
        }
    }

    // Group by equal departure time: [groupStart, groupEnd).
    int groupStart = 0;
    int prevGroupStart = -1;  // previous group's bounds
    int prevGroupEnd = -1;
    while (groupStart < n) {
        const Minutes dep = sorted[groupStart].departure;
        int groupEnd = groupStart + 1;
        while (groupEnd < n && sorted[groupEnd].departure == dep) ++groupEnd;

        // hard 3: transferBetweenTwoFlightsCost — a pair (a, b) is
        // departure-consecutive iff a is ALONE on its departure time and b is
        // in the very next group (any other same-time-as-a assignment `c`
        // satisfies dep(a) <= dep(c) < dep(b), which rules the
        // pair out).
        if (prevGroupStart >= 0 && prevGroupEnd - prevGroupStart == 1) {
            const Leg& a = sorted[prevGroupStart];
            const int arrAirport = a.arrivalAirport;
            for (int k = groupStart; k < groupEnd; ++k) {
                if (sorted[k].departureAirport != arrAirport) ++stats.transferMismatches;
            }
        }

        // soft 5: firstAssignmentNotDepartingFromHomeCost — every member of
        // the FIRST departure-time group counts.
        if (groupStart == 0) {
            for (int k = groupStart; k < groupEnd; ++k) {
                if (sorted[k].departureAirport != home) ++stats.firstNotHome;
            }
        }
        // soft 6: lastAssignmentNotArrivingAtHomeCost — every member of the
        // LAST departure-time group counts.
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

Score ScoreCalculator::score(FlightCrewSchedule& schedule) {
    prepare(schedule);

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
    schedule.score = score;
    return score;
}

}  // namespace fcs
