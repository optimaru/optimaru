#ifndef ST_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP
#define ST_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP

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

// Two lessons clash in a slot when they share the class or a teacher. A lesson that goes to another
// slot sends those it clashes with there back to the slot it leaves, and so on: the Kempe chain
// (core/optimaru/move/small/kempe_chain.hpp) moves all of them at once.
//
// Lessons of a block do not take part, and a chain that needs a slot some lesson may not use is no
// move. Room types are left to the score.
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

class KempeChainMove final : public optimaru::KempeChainMove<Timetable, SharedClassOrTeacher> {
public:
    static constexpr const char* kSetting = "kempe_chain";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "two slots trade a chain of lessons that share a class "
            "or a teacher, so that nobody is in two places.";
    // Half the share of a move of weight 1.
    static constexpr double kWeight = 0.5;

    template <typename Context>
    static std::unique_ptr<KempeChainMove> from(const Context& context) {
        return std::make_unique<KempeChainMove>(
                SharedClassOrTeacher(context.calculator, context.allowedSlots));
    }
    using optimaru::KempeChainMove<Timetable, SharedClassOrTeacher>::KempeChainMove;
};

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP
