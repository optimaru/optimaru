#ifndef ST_SCORE_CONSTRAINT_TEACHER_TEACHER_GAP_COST_HPP
#define ST_SCORE_CONSTRAINT_TEACHER_TEACHER_GAP_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// Idle periods inside a teacher's day: last - first + 1 - busy periods, summed over (teacher, day).
struct TeacherGapCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 20.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TeacherGapCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("teacherGapCost", weight, kDefaultLevel, Occupancy::kGap) {}
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_TEACHER_TEACHER_GAP_COST_HPP
