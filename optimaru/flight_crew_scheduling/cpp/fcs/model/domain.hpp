#ifndef FCS_DOMAIN_HPP
#define FCS_DOMAIN_HPP

#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace fcs {

// Minutes from an arbitrary reference (day 0, 00:00 UTC; the Python models use the Unix epoch). A
// calendar date is floor(minutes / MINUTES_PER_DAY).
using Minutes = std::int64_t;
using DayIndex = std::int64_t;

constexpr Minutes MINUTES_PER_DAY = 24 * 60;

inline DayIndex dayOf(Minutes m) {
    // Floor division, for negative minutes too.
    return m >= 0 ? m / MINUTES_PER_DAY : -((-m + MINUTES_PER_DAY - 1) / MINUTES_PER_DAY);
}

// The engine's own score, without a medium level.
using Score = optimaru::Score;

// An airport, referenced by its index in FlightCrewSchedule::airports.
struct Airport {
    std::string code;  // IATA 3-letter code
    std::string name;
    double latitude = 0.0;
    double longitude = 0.0;
};

// A crew member.
struct Employee {
    std::string id;
    std::string name;
    int homeAirport = -1;  // index into airports
    std::vector<std::string> skills;
    std::set<DayIndex> unavailableDays;
};

struct Flight {
    std::string flightNumber;
    int departureAirport = -1;  // index into airports
    Minutes departureUTC = 0;
    int arrivalAirport = -1;  // index into airports
    Minutes arrivalUTC = 0;
};

// One crew seat of a flight. `employee` is the decision variable (-1 = unassigned).
struct FlightAssignment {
    std::string id;
    int flight = -1;  // index into flights
    int indexInFlight = 0;
    std::string requiredSkill;

    int employee = -1;  // decision variable; -1 == unassigned

    // Pinned seats keep their employee and still count in the score.
    bool pinned = false;

    // Set by ScoreCalculator::prepare. Last, so that brace-initialisers can leave it out.
    int requiredSkillId = -1;  // interned requiredSkill; -1 == none required (empty)
};

// The problem and its solution.
struct FlightCrewSchedule {
    std::vector<Airport> airports;
    std::vector<Employee> employees;
    std::vector<Flight> flights;
    std::vector<FlightAssignment> flightAssignments;

    Score score;

    // Set by ScoreCalculator::prepare, so that the skill ids are interned once.
    bool prepared = false;

    // Filled by ScoreCalculator::prepare:
    int skillCount = 0;
    // employeeIndex * skillCount + skillId -> has skill
    std::vector<char> employeeSkillFlat;
    // The days the flights span. Unavailable days outside them are not stored: no flight touches
    // them.
    DayIndex minDay = 0;
    int dayCount = 0;
    // employeeIndex * dayCount + (day - minDay) -> unavailable
    std::vector<char> employeeUnavailableFlat;
    std::vector<DayIndex> flightDepDay;
    std::vector<DayIndex> flightArrDay;

    // Lookups of the prepared tables.
    bool employeeHasSkill(int employeeIndex, int skillId) const {
        return employeeSkillFlat[static_cast<std::size_t>(employeeIndex) * skillCount + skillId] !=
               0;
    }
    bool employeeUnavailableOn(int employeeIndex, DayIndex day) const {
        if (day < minDay || day >= minDay + dayCount) return false;
        return employeeUnavailableFlat[static_cast<std::size_t>(employeeIndex) * dayCount +
                                       static_cast<std::size_t>(day - minDay)] != 0;
    }

    // The flight of an assignment, and its values.
    Minutes departureOf(int assignmentIndex) const {
        return flights[flightAssignments[assignmentIndex].flight].departureUTC;
    }
    Minutes arrivalOf(int assignmentIndex) const {
        return flights[flightAssignments[assignmentIndex].flight].arrivalUTC;
    }
    int departureAirportOf(int assignmentIndex) const {
        return flights[flightAssignments[assignmentIndex].flight].departureAirport;
    }
    int arrivalAirportOf(int assignmentIndex) const {
        return flights[flightAssignments[assignmentIndex].flight].arrivalAirport;
    }
};

}  // namespace fcs

// Entities are flight assignments, the variable is FlightAssignment::employee, the values are the
// employees.
template <>
struct optimaru::SolutionTraits<fcs::FlightCrewSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const fcs::FlightCrewSchedule& s) {
        return static_cast<int>(s.flightAssignments.size());
    }
    static int value_count(const fcs::FlightCrewSchedule& s) {
        return static_cast<int>(s.employees.size());
    }
    static int value_of(const fcs::FlightCrewSchedule& s, int assignmentIndex) {
        return s.flightAssignments[assignmentIndex].employee;
    }
    static void assign(fcs::FlightCrewSchedule& s, int assignmentIndex, int employeeIndex) {
        s.flightAssignments[assignmentIndex].employee = employeeIndex;
    }
    static bool is_pinned(const fcs::FlightCrewSchedule& s, int assignmentIndex) {
        return s.flightAssignments[assignmentIndex].pinned;
    }
};

#endif  // FCS_DOMAIN_HPP
