#ifndef ST_SCORE_CALCULATION_OBJECTIVE_WEIGHTS_HPP
#define ST_SCORE_CALCULATION_OBJECTIVE_WEIGHTS_HPP

#include "st/score/constraint/class_gap_cost.hpp"
#include "st/score/constraint/slot/avoided_period_cost.hpp"
#include "st/score/constraint/slot/non_preferred_period_cost.hpp"
#include "st/score/constraint/teacher/teacher_free_day_cost.hpp"
#include "st/score/constraint/teacher/teacher_gap_cost.hpp"
#include "st/score/constraint/teacher/teacher_workday_cost.hpp"

namespace st::canon {

// The soft weights of Solver::solve(table), named like the constraints; the defaults are the
// components' kDefaultWeight. 0 removes a term. solve(table, calculator) does not read them.
struct ObjectiveWeights {
    double teacherGapCost = TeacherGapCost::kDefaultWeight;
    double teacherWorkdayCost = TeacherWorkdayCost::kDefaultWeight;
    double teacherFreeDayCost = TeacherFreeDayCost::kDefaultWeight;
    double classGapCost = ClassGapCost::kDefaultWeight;
    double avoidedPeriodCost = AvoidedPeriodCost::kDefaultWeight;
    double nonPreferredPeriodCost = NonPreferredPeriodCost::kDefaultWeight;
};

}  // namespace st::canon

#endif  // ST_SCORE_CALCULATION_OBJECTIVE_WEIGHTS_HPP
