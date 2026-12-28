#ifndef ES_SCORE_CONSTRAINT_ROW_RULES_HPP
#define ES_SCORE_CONSTRAINT_ROW_RULES_HPP

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "es/model/domain.hpp"

namespace es {

// What a unit constraint asks of one employee's row of days, for a move that builds the row day by
// day: cost() only prices a finished one. A constraint that can say it also derives from
// DescribesRow. The costs are raw, before exponent, offset and weight; an entry does not name its
// constraint, so ask each one with a RowRules of its own.
//
// A row has at most one shift per day. Only moves read this, the score is cost()'s: an entry may
// leave out what a row built from scratch does not meet (runs or weeks of pinned days only, a week
// before the first or after the last shift), and the move's guess is then a little off.
//
// Location "" = any work. min 0 and max kNoMax bind nothing (kNoMax is the largest integer: do not
// add to it).
struct RowRules {
    static constexpr std::int64_t kNoMax = std::numeric_limits<std::int64_t>::max();

    // Runs of consecutive days at `location`: the days missing to min or beyond max. With
    // `waive_min_at_end` a run that reaches the last day is never too short.
    struct Run {
        std::string location;
        std::int64_t min = 0, max = kNoMax;
        bool waive_min_at_end = true;
    };
    // Runs of days off between two worked days: the days missing or beyond.
    struct Gap {
        std::int64_t min = 0, max = kNoMax;
    };
    // After `work_days` or more worked days in a row, the days missing to `rest_days` off before
    // the next work.
    struct RestAfterRun {
        int work_days = 0, rest_days = 0;
    };
    // 1 for each place where the days match the tokens of DayPatternCost.
    struct Pattern {
        std::vector<std::string> tokens;
    };
    // Over the days first_day..last_day, the number of shifts at `location` (or their minutes, with
    // `minutes`): what is missing to min or beyond max. `days`, when not empty, marks per day of
    // the schedule which ones count. The range may end after the last day, or be past it
    // altogether: walk first_day..min(last_day, horizon - 1).
    struct Total {
        int first_day = 0, last_day = -1;
        std::string location;
        bool minutes = false;
        std::int64_t min = 0, max = kNoMax;
        std::vector<char> days;
    };
    // Weekends with work on Saturday or Sunday, beyond max. `first_weekday` is the weekday of day 0
    // (0 = Monday). For constraints a build adds; none here limits weekends.
    struct Weekends {
        int max = 0;
        int first_weekday = 0;
    };

    std::vector<Run> runs;
    std::vector<Gap> gaps;
    std::vector<RestAfterRun> rests;
    std::vector<Pattern> patterns;
    std::vector<Total> totals;
    std::vector<Weekends> weekends;

    bool empty() const {
        return runs.empty() && gaps.empty() && rests.empty() && patterns.empty() &&
               totals.empty() && weekends.empty();
    }
};

// Second base of a unit constraint that describes itself. `horizon` = the last day a shift starts
// on, plus 1.
struct DescribesRow {
    virtual ~DescribesRow() = default;
    // Adds what this constraint asks of `unit` to `rules`. Nothing added means that it does not
    // apply to the employee, or that RowRules cannot express it (a shift scope).
    virtual void describe_row(const EmployeeSchedule& schedule, int unit, int horizon,
                              RowRules& rules) const = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_ROW_RULES_HPP
