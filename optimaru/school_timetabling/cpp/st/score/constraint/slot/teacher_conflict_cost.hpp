#ifndef ST_SCORE_CONSTRAINT_SLOT_TEACHER_CONFLICT_COST_HPP
#define ST_SCORE_CONSTRAINT_SLOT_TEACHER_CONFLICT_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

namespace detail {

// Number of teachers standing in both lessons (teacherConflictCost counts one
// conflict pair per shared teacher; teacher lists are tiny). A teacher listed
// several times counts once per listing, as in the per-(teacher, slot) counts.
inline int sharedTeachers(const Lesson& a, const Lesson& b) {
    int shared = 0;
    for (int x : a.teachers) {
        for (int y : b.teachers) shared += (x == y) ? 1 : 0;
    }
    return shared;
}

// Conflict pairs inside one lesson: a merged parallel group lists a teacher
// once per section they take, and two sections at once is a clash wherever
// the lesson sits (C(n, 2) per teacher listed n times).
inline int repeatedTeachers(const Lesson& lesson) {
    int pairs = 0;
    for (std::size_t a = 0; a < lesson.teachers.size(); ++a) {
        for (std::size_t b = a + 1; b < lesson.teachers.size(); ++b)
            pairs += (lesson.teachers[a] == lesson.teachers[b]) ? 1 : 0;
    }
    return pairs;
}

}  // namespace detail

// teacherConflictCost — hard, weight 1. Raw cost per slot = one point per
// shared teacher per pair of lessons on it (team teaching occupies the slot
// once per teacher, like per-(teacher, slot) counts:
// C(n, 2) per (teacher, slot)), so 0 = no teacher stands in two lessons at
// once. A lesson that lists one teacher twice (a merged parallel group whose
// sections share a teacher) pairs with itself.
struct TeacherConflictCost final : SlotLoadConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TeacherConflictCost(double weight = kDefaultWeight)
        : SlotLoadConstraint("teacherConflictCost", weight, kDefaultLevel) {}
    double cost(const Timetable& table, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t pairs = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            pairs += detail::repeatedTeachers(table.lessons[members[a]]);
            for (std::size_t b = a + 1; b < members.size(); ++b) {
                pairs += detail::sharedTeachers(table.lessons[members[a]],
                                                table.lessons[members[b]]);
            }
        }
        return static_cast<double>(pairs);
    }
    double delta_cost(const Timetable& /*table*/, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        return static_cast<double>(
                occupancy().marginal(occupancy().teachers(), unit, entity, pairsAmong));
    }
    double batch_delta_cost(const Timetable& /*table*/, int unit,
                            const std::vector<int>& /*members*/,
                            const optimaru::UnitBatch& batch) const override {
        return static_cast<double>(
                occupancy().batched(occupancy().teachers(), unit, batch, pairsAmong));
    }
    const optimaru::ViolationSource* violation_source() const override {
        return &occupancy().teacherClashes();
    }

private:
    static std::int64_t pairsAmong(int /*owner*/, int lessons) {
        return ScoreCalculator::pairs(lessons);
    }
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_SLOT_TEACHER_CONFLICT_COST_HPP
