#ifndef ST_SCORE_CONSTRAINT_TEACHER_TEACHER_WORKDAY_COST_HPP
#define ST_SCORE_CONSTRAINT_TEACHER_TEACHER_WORKDAY_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// (teacher, day) pairs with a lesson: the days teachers have to come in.
struct TeacherWorkdayCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 3.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit TeacherWorkdayCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("teacherWorkdayCost", weight, kDefaultLevel,
                                    Occupancy::kWorkday) {}
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_TEACHER_TEACHER_WORKDAY_COST_HPP
