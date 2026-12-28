#ifndef ST_SCORE_CONSTRAINT_TEACHER_TEACHER_FREE_DAY_COST_HPP
#define ST_SCORE_CONSTRAINT_TEACHER_TEACHER_FREE_DAY_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// (teacher, day) pairs with a lesson on a day the teacher asked to have free (preferred_free_days).
struct TeacherFreeDayCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 30.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TeacherFreeDayCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("teacherFreeDayCost", weight, kDefaultLevel,
                                    Occupancy::kFreeDay) {}
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_TEACHER_TEACHER_FREE_DAY_COST_HPP
