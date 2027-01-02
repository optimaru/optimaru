// Instances and checks shared by the C++ tests.
#ifndef FCS_TEST_FIXTURES_HPP
#define FCS_TEST_FIXTURES_HPP

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "fcs/constraints.hpp"
#include "fcs/model/domain.hpp"
#include "fcs/solver.hpp"
#include "optimaru/testing/check.hpp"

namespace fcs_test {

using namespace fcs;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkScore(const std::string& label, const Score& actual, long long expectedHard,
                       double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-48s got=%s expected=%lldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// `airportCount` airports and `employeeCount` crew members with the same skill and home airport 0.
inline FlightCrewSchedule makeBase(int airportCount, int employeeCount) {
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

inline int addFlight(FlightCrewSchedule& s, int departureAirport, Minutes departure,
                     int arrivalAirport, Minutes arrival) {
    Flight flight;
    flight.flightNumber = "F" + std::to_string(s.flights.size());
    flight.departureAirport = departureAirport;
    flight.departureUTC = departure;
    flight.arrivalAirport = arrivalAirport;
    flight.arrivalUTC = arrival;
    s.flights.push_back(flight);
    return static_cast<int>(s.flights.size()) - 1;
}

inline int addAssignment(FlightCrewSchedule& s, int flight, int employee,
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

// A random instance for the incremental check and the solves.
inline FlightCrewSchedule buildRandomInstance(int flightCount, int employeeCount,
                                              std::uint64_t seed) {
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

// Every constraint, one that is off by default at weight 1 so that a wrong delta shows.
inline void assembleAll(DecomposedCalculator& calculator) {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    assembly.into(calculator);
}

// Every move of move/custom/, one that is off by default too.
inline void turnOnEveryMove(Solver::Config& config) {
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.template on<typename decltype(tag)::type>() = true; });
}

}  // namespace fcs_test

#endif  // FCS_TEST_FIXTURES_HPP
