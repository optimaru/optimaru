// Unit tests of the flight-crew-scheduling solver.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "fcs/constraints.hpp"
#include "fcs/model/domain.hpp"
#include "fcs/score/calculation/score_calculator.hpp"
#include "fcs/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace fcs;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkScore(const std::string& label, const Score& actual, long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-46s got=%s expected=%ldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// `airportCount` airports and `employeeCount` crew members with the same skill and home airport 0.
FlightCrewSchedule makeBase(int airportCount, int employeeCount) {
    FlightCrewSchedule s;
    for (int a = 0; a < airportCount; ++a)
        s.airports.push_back({"A" + std::to_string(a), "", 0.0, 0.0});
    for (int e = 0; e < employeeCount; ++e) {
        Employee employee;
        employee.id = std::to_string(e);
        employee.name = "E" + std::to_string(e);
        employee.homeAirport = 0;
        employee.skills = {"Pilot"};
        s.employees.push_back(employee);
    }
    return s;
}

int addFlight(FlightCrewSchedule& s, int departureAirport, Minutes departure, int arrivalAirport,
              Minutes arrival) {
    Flight flight;
    flight.flightNumber = "F" + std::to_string(s.flights.size());
    flight.departureAirport = departureAirport;
    flight.departureUTC = departure;
    flight.arrivalAirport = arrivalAirport;
    flight.arrivalUTC = arrival;
    s.flights.push_back(flight);
    return static_cast<int>(s.flights.size()) - 1;
}

int addAssignment(FlightCrewSchedule& s, int flight, int employee,
                  const std::string& requiredSkill = "Pilot") {
    FlightAssignment assignment;
    assignment.id = std::to_string(s.flightAssignments.size());
    assignment.flight = flight;
    assignment.indexInFlight = static_cast<int>(s.flightAssignments.size()) + 1;
    assignment.requiredSkill = requiredSkill;
    assignment.employee = employee;
    s.flightAssignments.push_back(assignment);
    return static_cast<int>(s.flightAssignments.size()) - 1;
}

// Each constraint alone, against scores computed by hand.
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint in isolation ==\n");

    // requiredSkillCost.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].skills = {"2"};
        const int f = addFlight(s, 0, 0, 1, 60);
        addAssignment(s, f, 0, "1");
        checkScore("requiredSkillCost missing", ScoreCalculator::score(s), -100,
                   -1000);  // last assignment arrives at 1 != home 0
    }
    {
        FlightCrewSchedule s = makeBase(2, 1);
        const int f = addFlight(s, 0, 0, 0, 60);
        addAssignment(s, f, 0, "Pilot");
        checkScore("requiredSkillCost held (zero, home round trip)", ScoreCalculator::score(s), 0,
                   0);
    }
    // An empty required skill asks for none, in the full and in the incremental score.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].skills = {};
        const int f = addFlight(s, 0, 0, 0, 60);
        addAssignment(s, f, 0, "");
        checkScore("requiredSkillCost: no skill required (zero)", ScoreCalculator::score(s), 0, 0);
        DecomposedCalculator calc;
        addDefaultConstraints(calc);
        optimaru::Editor<FlightCrewSchedule> editor(s, calc);
        checkScore("requiredSkillCost: no skill required, incremental", editor.score(), 0, 0);
        editor.assign(0, -1);
        editor.assign(0, 0);
        checkScore("requiredSkillCost: no skill required, after a move", editor.score(), 0, 0);
    }
    // A flight that arrives before it departs is refused.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 60, 0, 0), 0);
        bool refused = false;
        try {
            ScoreCalculator::score(s);
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        check(refused, "a flight arriving before it departs is refused");
    }

    // flightConflictCost: [0,10) and [1,11) overlap -> -10. They are also a consecutive pair, but
    // connected, and both start and end at home.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 0, 0, 10), 0);
        addAssignment(s, addFlight(s, 0, 1, 0, 11), 0);
        checkScore("flightConflictCost overlapping pair", ScoreCalculator::score(s), -10, 0);
    }
    // Three mutually overlapping flights -> C(3,2) = 3 pairs.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 0, 0, 100), 0);
        addAssignment(s, addFlight(s, 0, 10, 0, 100), 0);
        addAssignment(s, addFlight(s, 0, 20, 0, 100), 0);
        // Consecutive, but each lands where the next departs.
        checkScore("flightConflictCost triple", ScoreCalculator::score(s), -30, 0);
    }
    // Touching intervals ([0,10) then [10,20)) do not overlap.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 0, 0, 10), 0);
        addAssignment(s, addFlight(s, 0, 10, 0, 20), 0);
        checkScore("flightConflictCost touching = none (zero)", ScoreCalculator::score(s), 0, 0);
    }
    // Different employees never conflict.
    {
        FlightCrewSchedule s = makeBase(2, 2);
        addAssignment(s, addFlight(s, 0, 0, 0, 10), 0);
        addAssignment(s, addFlight(s, 0, 1, 0, 11), 1);
        checkScore("flightConflictCost different employees", ScoreCalculator::score(s), 0, 0);
    }

    // transferBetweenTwoFlightsCost: three flights 0->1 at 0, 11 and 13, no overlap. Both
    // consecutive pairs are broken -> -2. The first departs from home; the last arrives at 1 ->
    // -1000.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 0, 1, 10), 0);
        addAssignment(s, addFlight(s, 0, 11, 1, 12), 0);
        addAssignment(s, addFlight(s, 0, 13, 1, 14), 0);
        checkScore("transferBetweenTwoFlightsCost two broken", ScoreCalculator::score(s), -2,
                   -1000);
    }
    // A connected round trip 0->1, 1->0.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        addAssignment(s, addFlight(s, 0, 0, 1, 10), 0);
        addAssignment(s, addFlight(s, 1, 20, 0, 30), 0);
        checkScore("transferBetweenTwoFlightsCost connected (zero)", ScoreCalculator::score(s), 0,
                   0);
    }
    // A tie on the later side: a at 0, b and c at 20. Both (a,b) and (a,c) are consecutive and
    // broken -> -2. b and c overlap -> -10. Both are last and land at home; a departs from home.
    {
        FlightCrewSchedule s = makeBase(3, 1);
        addAssignment(s, addFlight(s, 0, 0, 1, 10), 0);
        addAssignment(s, addFlight(s, 2, 20, 0, 30), 0);
        addAssignment(s, addFlight(s, 2, 20, 0, 30), 0);
        checkScore("transfer tie on second group (2 pairs + conflict)", ScoreCalculator::score(s),
                   -2 - 10, 0);
    }
    // A tie on the earlier side: a and b at 0 start no pair, although the connection to c (at 20)
    // is broken. a and b overlap -> -10. Both are first and depart from home; c lands at home.
    {
        FlightCrewSchedule s = makeBase(3, 1);
        addAssignment(s, addFlight(s, 0, 0, 1, 10), 0);
        addAssignment(s, addFlight(s, 0, 0, 1, 10), 0);
        addAssignment(s, addFlight(s, 2, 20, 0, 30), 0);
        checkScore("transfer tie on first group suppresses pair", ScoreCalculator::score(s), -10,
                   0);
    }

    // employeeUnavailabilityCost.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].unavailableDays = {5};
        // Departs on the unavailable day 5; a round trip.
        addAssignment(s, addFlight(s, 0, 5 * MINUTES_PER_DAY, 0, 5 * MINUTES_PER_DAY + 10), 0);
        checkScore("employeeUnavailabilityCost at departure", ScoreCalculator::score(s), -10, 0);
    }
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].unavailableDays = {5};
        // Departs on day 4, arrives on day 5.
        addAssignment(s, addFlight(s, 0, 4 * MINUTES_PER_DAY, 0, 5 * MINUTES_PER_DAY + 10), 0);
        checkScore("employeeUnavailabilityCost during flight", ScoreCalculator::score(s), -10, 0);
    }
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].unavailableDays = {5};
        // Flies a day later.
        addAssignment(s, addFlight(s, 0, 6 * MINUTES_PER_DAY, 0, 6 * MINUTES_PER_DAY + 10), 0);
        checkScore("employeeUnavailabilityCost available (zero)", ScoreCalculator::score(s), 0, 0);
    }

    // firstAssignmentNotDepartingFromHomeCost, with the other costs that come along.
    //   Employee 0 (home 0): 1->2 at 0, 1 and 1.
    //     first: departs 1 != 0 -> -1000
    //     last: the two at 1 arrive 2 != 0 -> -2000
    //     conflicts: 3 pairs -> -30
    //     transfers: from the first to each of the two, 2 != 1 -> -2
    //   Employee 1 (home 2): 2->3 at 0.
    //     first: departs from home; last: arrives 3 != 2 -> -1000
    {
        FlightCrewSchedule s = makeBase(4, 2);
        s.employees[0].homeAirport = 0;
        s.employees[1].homeAirport = 2;
        addAssignment(s, addFlight(s, 1, 0, 2, 10), 0);
        addAssignment(s, addFlight(s, 1, 1, 2, 10), 0);
        addAssignment(s, addFlight(s, 1, 1, 2, 10), 0);
        addAssignment(s, addFlight(s, 2, 0, 3, 10), 1);
        checkScore("first/last not home (combined)", ScoreCalculator::score(s), -32, -4000);
    }
    // lastAssignmentNotArrivingAtHomeCost. Employee 0 (home 0): 1->2 [0,10), 2->3 [11,12),
    // connected; first departs 1 -> -1000, last arrives 3 -> -1000. Employee 1 (home 1): 1->2, 2->1
    // -> 0.
    {
        FlightCrewSchedule s = makeBase(4, 2);
        s.employees[0].homeAirport = 0;
        s.employees[1].homeAirport = 1;
        addAssignment(s, addFlight(s, 1, 0, 2, 10), 0);
        addAssignment(s, addFlight(s, 2, 11, 3, 12), 0);
        addAssignment(s, addFlight(s, 1, 0, 2, 10), 1);
        addAssignment(s, addFlight(s, 2, 11, 1, 12), 1);
        checkScore("last not arriving home", ScoreCalculator::score(s), 0, -2000);
    }

    // Unassigned assignments cost nothing.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].skills = {"2"};
        const int f = addFlight(s, 1, 0, 1, 10);
        addAssignment(s, f, -1, "1");
        checkScore("unassigned contributes nothing", ScoreCalculator::score(s), 0, 0);
    }
    // Pinned assignments are scored like any other.
    {
        FlightCrewSchedule s = makeBase(2, 1);
        s.employees[0].skills = {"2"};
        const int f = addFlight(s, 0, 0, 0, 10);
        addAssignment(s, f, 0, "1");
        s.flightAssignments.back().pinned = true;
        checkScore("pinned assignment still scored", ScoreCalculator::score(s), -100, 0);
    }
    std::printf("\n");
}

// A random instance for the incremental check and the solves.
FlightCrewSchedule buildRandomInstance(int flightCount, int employeeCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    FlightCrewSchedule s = makeBase(4, employeeCount);
    const std::vector<std::string> skills = {"Pilot", "Flight attendant"};
    for (int e = 0; e < employeeCount; ++e) {
        s.employees[e].homeAirport = static_cast<int>(rng() % 4);
        s.employees[e].skills = {skills[rng() % 2]};
        if (rng() % 4 == 0) s.employees[e].unavailableDays = {static_cast<DayIndex>(rng() % 3)};
    }
    for (int f = 0; f < flightCount; ++f) {
        const int dep = static_cast<int>(rng() % 4);
        const int arr = static_cast<int>(rng() % 4);  // same airport allowed
        const Minutes depTime = static_cast<Minutes>(rng() % (3 * 24)) * 60;
        const Minutes duration = 60 + static_cast<Minutes>(rng() % (12 * 60));
        const int flight = addFlight(s, dep, depTime, arr, depTime + duration);
        addAssignment(s, flight, -1, skills[rng() % 2]);
        if (rng() % 2 == 0) addAssignment(s, flight, -1, skills[rng() % 2]);
    }
    return s;
}

// Random changes and swaps (unassignments included) through the Editor: the kept-up score of the
// default assembly equals the full recompute.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    FlightCrewSchedule s = buildRandomInstance(/*flights*/ 18, /*employees*/ 8, /*seed*/ 7);

    ScoreCalculator::prepare(s);  // the components require it
    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<FlightCrewSchedule> editor(s, calc);
    FlightCrewSchedule shadow = s;

    std::mt19937_64 rng(123);
    const int assignmentCount = static_cast<int>(s.flightAssignments.size());
    const int employeeCount = static_cast<int>(s.employees.size());
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A change; 10% of the time to unassigned.
            const int assignment = static_cast<int>(rng() % assignmentCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % employeeCount);
            editor.assign(assignment, value);
        } else {
            // A swap.
            const int a = static_cast<int>(rng() % assignmentCount);
            const int b = static_cast<int>(rng() % assignmentCount);
            const int va = s.flightAssignments[a].employee;
            const int vb = s.flightAssignments[b].employee;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        // Full recompute on the same assignment.
        for (int i = 0; i < assignmentCount; ++i) {
            shadow.flightAssignments[i].employee = s.flightAssignments[i].employee;
        }
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    FlightCrewSchedule s = buildRandomInstance(/*flights*/ 12, /*employees*/ 6, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ScoreChecks::Full covers ruin and recreate too.
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    bool corrupted = false;
    Score final{};
    try {
        Solver solver(config);
        solver.solve(s);
        final = s.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(s);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned assignments keep their employee through a solve, and every other one gets one.
void verifyPinnedSolve() {
    std::printf("== (d) Pinned assignment survives a solve ==\n");
    FlightCrewSchedule s = buildRandomInstance(/*flights*/ 8, /*employees*/ 6, /*seed*/ 21);
    s.flightAssignments[0].employee = 3;
    s.flightAssignments[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.seed = 5;
    Solver solver(config);
    solver.solve(s);

    check(s.flightAssignments[0].employee == 3, "pinned assignment kept its employee");
    bool allAssigned = true;
    for (const FlightAssignment& assignment : s.flightAssignments) {
        if (assignment.employee < 0) allAssigned = false;
    }
    check(allAssigned, "every assignment has an employee after the solve");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyIncremental();
    verifyFullAssertSolve();
    verifyPinnedSolve();

    if (failures == 0) {
        std::printf("All flight-crew-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d flight-crew-scheduling check(s) FAILED.\n", failures);
    return 1;
}
