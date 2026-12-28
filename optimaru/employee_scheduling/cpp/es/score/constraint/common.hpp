#ifndef ES_SCORE_CONSTRAINT_COMMON_HPP
#define ES_SCORE_CONSTRAINT_COMMON_HPP
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "es/model/domain.hpp"
#include "es/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace es {

// What all constraint components share. A unit is an employee, its members are the shifts assigned
// to it. The default components use the ScoreCalculator helpers, so the default assembly gives
// exactly the score of the full recompute.
//
// A component <Subject>Cost has the registry name <subject>Cost (required_skill_cost in Python),
// declares kDefaultWeight and kDefaultLevel, and takes the weight first, then its parameters, each
// with a default. With parameters it sets `label`, which tells its instances apart in
// constraint_totals(). A reward has a raw cost <= 0 and sets `reward = true; level_flippable =
// false;`.

using DecomposedCalculator = optimaru::DecomposedObjective<EmployeeSchedule>;
using ConstraintAssembly = optimaru::ConstraintAssembly<EmployeeSchedule>;
using EsUnitConstraint = optimaru::UnitConstraint<EmployeeSchedule>;
using EsGlobalConstraint = optimaru::GlobalConstraint<EmployeeSchedule>;

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_COMMON_HPP
