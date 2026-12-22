#ifndef ST_QUICKSTART_CONSTRAINTS_HPP
#define ST_QUICKSTART_CONSTRAINTS_HPP

#include <memory>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "st/model/domain.hpp"
#include "st/score/constraint/quickstart/lesson_pairs.hpp"

namespace st {

// The quickstart model's seven constraints, in the order of ScoreCalculator.
inline void addQuickstartConstraints(optimaru::DecomposedObjective<Timetable>& calculator) {
    using optimaru::Level;
    const auto add = [&calculator](const char* name, Level level, LessonPairs::Term term) {
        calculator.add(std::make_unique<LessonPairsConstraint>(name, level, term));
    };
    add("roomConflictCost", Level::Hard, LessonPairs::kRoomConflict);
    add("teacherConflictCost", Level::Hard, LessonPairs::kTeacherConflict);
    add("classConflictCost", Level::Hard, LessonPairs::kClassConflict);
    add("teacherUnavailabilityCost", Level::Hard, LessonPairs::kTeacherUnavailability);
    add("teacherRoomChangeCost", Level::Soft, LessonPairs::kTeacherRoomChange);
    add("teacherTimeEfficiencyCost", Level::Soft, LessonPairs::kTeacherTimeEfficiency);
    add("classSubjectRepeatCost", Level::Soft, LessonPairs::kClassSubjectRepeat);
}

}  // namespace st

#endif  // ST_QUICKSTART_CONSTRAINTS_HPP
