#ifndef ST_MOVE_CUSTOM_KEMPE_CHAIN_HPP
#define ST_MOVE_CUSTOM_KEMPE_CHAIN_HPP

#include <algorithm>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"
#include "optimaru/move/small/kempe_chain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/utils/random.hpp"

namespace st::canon {

// Two lessons clash in a slot when they share the class or a teacher. Taking a
// lesson to another slot sends the lesson of its class and those of its
// teachers there back to the slot it leaves, which may clash in turn: the
// Kempe chain (core/optimaru/move/small/kempe_chain.hpp) trades the whole chain at once,
// so that neither a class nor a teacher is in two places on the way.
//
// A lesson of a block does not join (blocks move as a unit, see
// SmartClassSwapMove), and nobody goes to a slot that is not allowed: a chain that
// needs one is no move. Room types are not part of the relation: the score
// judges them.
struct SharedClassOrTeacher : optimaru::KempeRelation<Timetable> {
    const optimaru::DecomposedObjective<Timetable>* calculator;
    std::shared_ptr<const std::vector<std::vector<int>>> allowedSlots;

    SharedClassOrTeacher(const optimaru::DecomposedObjective<Timetable>& objective,
                         std::shared_ptr<const std::vector<std::vector<int>>> allowed)
        : calculator(&objective), allowedSlots(std::move(allowed)) {}

    void neighbours(const Timetable& table, int entity, int slot, std::vector<int>& out) const {
        const Lesson& lesson = table.lessons[entity];
        for (int other : calculator->members_of(slot)) {
            const Lesson& there = table.lessons[other];
            if (there.classGroupId == lesson.classGroupId || shareTeacher(lesson, there))
                out.push_back(other);
        }
    }

    bool admit(const Timetable& table, int entity, int, int slot) const {
        const Lesson& lesson = table.lessons[entity];
        return lesson.blockGroup < 0 && Timetable::slotAllowed(lesson, slot);
    }

    int draw_partner(const Timetable&, int entity, int, std::mt19937_64& rng) const {
        const std::vector<int>& slots = (*allowedSlots)[entity];
        return slots.empty() ? -1
                             : slots[static_cast<std::size_t>(optimaru::random_index(
                                       rng, static_cast<int>(slots.size())))];
    }

private:
    static bool shareTeacher(const Lesson& a, const Lesson& b) {
        return std::any_of(a.teachers.begin(), a.teachers.end(), [&](int teacher) {
            return std::find(b.teachers.begin(), b.teachers.end(), teacher) != b.teachers.end();
        });
    }
};

using KempeChainMove = optimaru::KempeChainMove<Timetable, SharedClassOrTeacher>;

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_KEMPE_CHAIN_HPP
