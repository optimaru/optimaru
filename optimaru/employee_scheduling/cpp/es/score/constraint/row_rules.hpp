#ifndef ES_SCORE_CONSTRAINT_ROW_RULES_HPP
#define ES_SCORE_CONSTRAINT_ROW_RULES_HPP

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "es/model/domain.hpp"

namespace es {

// ---------------------------------------------------------------------------
// RowRules: a unit constraint's rule in the terms of one worker's row
// ---------------------------------------------------------------------------
// A move that builds a worker's row day by day needs to know what a rule reads
// of the days so far (a run length, a count), which cost() does not tell: it
// only prices a finished row. A constraint that says so derives from
// DescribesRow as well and adds its rule in these terms. Each entry's raw cost
// is the constraint's own (before its exponent, offset and weight).
//
// A row holds at most one shift a day: a constraint that counts distinct days
// and one that counts shifts say the same thing here.
//
// The description serves moves only. The score is cost()'s, so an entry may
// leave out what a row built from scratch does not meet (a run or a week made
// only of pinned days, a week before the first or after the last shift of the
// schedule): a move then proposes a row that scores a little other than it
// expected, and the objective judges it.
//
// "location" "" = any work, as in the constraints. Bounds: min 0 and
// max kNoMax bind nothing (kNoMax is the largest integer: compare with it, do
// not add to it).
//
// Ask each constraint with a RowRules of its own: an entry does not say which
// constraint, weight or level it came from.
struct RowRules {
    static constexpr std::int64_t kNoMax = std::numeric_limits<std::int64_t>::max();

    // Maximal runs of consecutive days at `location`: the shortfall of a run
    // below min and the excess of one above max, in days. A run that reaches
    // the last day has no shortfall when `waive_min_at_end`.
    struct Run {
        std::string location;
        std::int64_t min = 0, max = kNoMax;
        bool waive_min_at_end = true;
    };
    // Runs of days off between two worked days: shortfall and excess, in days.
    struct Gap {
        std::int64_t min = 0, max = kNoMax;
    };
    // After `work_days` or more worked days in a row, `rest_days` off before
    // the next work: the shortfall, in days.
    struct RestAfterRun {
        int work_days = 0, rest_days = 0;
    };
    // 1 for each place where the days match the tokens of DayPatternCost.
    struct Pattern {
        std::vector<std::string> tokens;
    };
    // The sum over the days first_day..last_day of 1 (`minutes` false) or of
    // the shift's length (`minutes` true) for each shift at `location`: the
    // shortfall below min and the excess above max. `days`, when not empty,
    // has a cell for each day of the horizon and marks the days that count.
    // The range is the rule's own, not clipped to the horizon: it may end
    // past the last day (the week the horizon cuts, a range the caller
    // named) or lie past it altogether. No shift starts on those days, so
    // they add nothing; walk first_day..min(last_day, horizon - 1).
    struct Total {
        int first_day = 0, last_day = -1;
        std::string location;
        bool minutes = false;
        std::int64_t min = 0, max = kNoMax;
        std::vector<char> days;
    };
    // Weekends with work on their Saturday or Sunday: the excess above max.
    // `first_weekday` is the weekday of day 0 (0 = Monday).
    // No constraint of this repository limits weekends; one of yours may.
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

// The second base of a unit constraint that describes its rule. `horizon` =
// the days of the schedule (the last day a shift starts on, plus 1).
struct DescribesRow {
    virtual ~DescribesRow() = default;
    // Adds this constraint's rule for `unit` to `rules`. Nothing added means
    // that the constraint does not apply to that worker or that RowRules
    // cannot say what it counts (a shift scope), not that no rule binds.
    virtual void describe_row(const EmployeeSchedule& schedule, int unit, int horizon,
                              RowRules& rules) const = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_ROW_RULES_HPP
