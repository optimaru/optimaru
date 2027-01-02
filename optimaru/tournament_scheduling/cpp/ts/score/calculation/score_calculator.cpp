#include "ts/score/calculation/score_calculator.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>

#include "optimaru/score/constraint/fairness.hpp"
#include "optimaru/utils/unique_ids.hpp"
#include "ts/constraints.hpp"

namespace ts {

double ScoreCalculator::unfairness(const std::vector<std::int64_t>& loads) {
    return optimaru::unfairness(loads);
}

void ScoreCalculator::validate(const TournamentSchedule& schedule) {
    // Results are read by id and name the team, so both must be unique.
    optimaru::require_unique_ids(schedule.teamAssignments, "team assignment");
    optimaru::require_unique_keys(schedule.teams, &Team::name, "team", "name");

    const int teamCount = schedule.teamCount();
    const int dayCount = schedule.dayCount();
    auto refuse = [](const std::string& who, const char* what, int value, int low, int count) {
        throw std::invalid_argument(who + ": " + what + " " + std::to_string(value) +
                                    " is out of range " + std::to_string(low) + ".." +
                                    std::to_string(count - 1));
    };
    for (const TeamAssignment& assignment : schedule.teamAssignments) {
        const std::string who = "team assignment " + std::to_string(assignment.id);
        if (assignment.day < 0 || assignment.day >= dayCount)
            refuse(who, "day", assignment.day, 0, dayCount);
        if (assignment.team < -1 || assignment.team >= teamCount)
            refuse(who, "team", assignment.team, -1, teamCount);
    }
    for (std::size_t i = 0; i < schedule.unavailabilityPenalties.size(); ++i) {
        const UnavailabilityPenalty& penalty = schedule.unavailabilityPenalties[i];
        const std::string who = "unavailability penalty " + std::to_string(i);
        if (penalty.team < 0 || penalty.team >= teamCount)
            refuse(who, "team", penalty.team, 0, teamCount);
        if (penalty.day < 0 || penalty.day >= dayCount)
            refuse(who, "day", penalty.day, 0, dayCount);
    }
}

Score ScoreCalculator::score(TournamentSchedule& schedule) {
    validate(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
    return schedule.score;
}

}  // namespace ts
