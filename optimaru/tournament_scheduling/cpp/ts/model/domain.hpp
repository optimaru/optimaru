#ifndef TS_DOMAIN_HPP
#define TS_DOMAIN_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/levels.hpp"

namespace ts {

// The score has three levels, the engine's (int64 hard, double soft) two:
//
//   hard = the hard level
//   soft = -(medium unfairness * kMediumScale + soft unfairness)
//
// Unfairness is rounded to 6 significant digits, and at the sizes of this use case the soft one
// stays far below 1e6 times the smallest medium difference, so medium always comes first.
//
// MediumFoldOf<TournamentSchedule> at the end of this header gives the same factor to the
// calculator. The weight of a medium constraint is in medium units, without the 1e6.
using Score = optimaru::Score;

constexpr double kMediumScale = 1e6;
constexpr optimaru::MediumFold kMediumFold = optimaru::MediumFold::into_soft(kMediumScale);

// A team; its index in TournamentSchedule::teams is the value of the decision variable. Results
// name it by `name`, so names must be unique (ScoreCalculator::validate).
struct Team {
    std::string name;
};

// A day. Assignments and penalties refer to it by its index in TournamentSchedule::days.
struct Day {
    int dateIndex = 0;
};

// The team cannot play on the day. See teamUnavailabilityCost: one point per fact, not per
// assignment.
struct UnavailabilityPenalty {
    int team = 0;  // index into teams
    int day = 0;   // index into days
};

// One match slot on a day. `team` is the decision variable (-1 = unassigned). `id` must be unique
// (ScoreCalculator::validate).
struct TeamAssignment {
    std::int64_t id = 0;
    int day = 0;         // index into days (problem fact)
    int indexInDay = 0;  // informational

    int team = -1;  // decision variable; -1 == unassigned

    // Keeps its team: scored like the others, never moved.
    bool pinned = false;
};

// The problem and its solution.
struct TournamentSchedule {
    std::vector<Team> teams;
    std::vector<Day> days;
    std::vector<UnavailabilityPenalty> unavailabilityPenalties;
    std::vector<TeamAssignment> teamAssignments;

    Score score;

    int teamCount() const { return static_cast<int>(teams.size()); }
    int dayCount() const { return static_cast<int>(days.size()); }
};

}  // namespace ts

// Entities are the team assignments, the variable is TeamAssignment::team, the values are the
// teams.
template <>
struct optimaru::SolutionTraits<ts::TournamentSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const ts::TournamentSchedule& s) {
        return static_cast<int>(s.teamAssignments.size());
    }
    static int value_count(const ts::TournamentSchedule& s) { return s.teamCount(); }
    static int value_of(const ts::TournamentSchedule& s, int assignmentIndex) {
        return s.teamAssignments[assignmentIndex].team;
    }
    static void assign(ts::TournamentSchedule& s, int assignmentIndex, int team) {
        s.teamAssignments[assignmentIndex].team = team;
    }
    static bool is_pinned(const ts::TournamentSchedule& s, int assignmentIndex) {
        return s.teamAssignments[assignmentIndex].pinned;
    }
};

// Engine soft = soft + medium * 1e6.
template <>
struct optimaru::MediumFoldOf<ts::TournamentSchedule> {
    static constexpr optimaru::MediumFold value = ts::kMediumFold;
};

#endif  // TS_DOMAIN_HPP
