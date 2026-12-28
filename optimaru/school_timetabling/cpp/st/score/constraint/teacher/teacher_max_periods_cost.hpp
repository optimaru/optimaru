#ifndef ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_PERIODS_COST_HPP
#define ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_PERIODS_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// A teacher's periods beyond the caps: per day max(0, busy periods - max_periods_per_day), plus per
// week max(0, busy periods - max_periods_per_week) (below 0 = unlimited).
struct TeacherMaxPeriodsCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeacherMaxPeriodsCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("teacherMaxPeriodsCost", weight, kDefaultLevel,
                                    Occupancy::kMaxPeriods) {}

    const optimaru::ViolationSource* violation_source() const override {
        return &context().overloadedTeachers();
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_TEACHER_TEACHER_MAX_PERIODS_COST_HPP
