#ifndef ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_CONSECUTIVE_PERIODS_COST_HPP
#define ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_CONSECUTIVE_PERIODS_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// Periods beyond max_consecutive_periods in a row: per (teacher, day), max(0, run - limit) summed
// over the busy runs.
struct TeacherMaxConsecutivePeriodsCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeacherMaxConsecutivePeriodsCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("teacherMaxConsecutivePeriodsCost", weight, kDefaultLevel,
                                    Occupancy::kMaxConsecutivePeriods) {}

    const optimaru::ViolationSource* violation_source() const override {
        return &context().longRuns();
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_CONSECUTIVE_PERIODS_COST_HPP
