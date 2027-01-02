#ifndef ST_MOVE_CUSTOM_UNASSIGN_MOVE_HPP
#define ST_MOVE_CUSTOM_UNASSIGN_MOVE_HPP

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "st/score/constraint/common.hpp"
#include "optimaru/move/custom/batch_move.hpp"

namespace st::canon {

// Takes one lesson out of the timetable; ReassignMove puts it back. Only when lessons may
// stay unassigned. The built-in moves draw values from [0, slotCount), so without it the search
// could never leave a lesson out.
//
// Starts from a lesson with a hard violation when there is one: dropping it is an improvement then,
// and the soft weight of unassignedLessonsCost makes the search look for a free slot again.
class UnassignMove final : public optimaru::BatchMove<Timetable> {
public:
    static constexpr const char* kSetting = "unassign";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "takes one lesson, or a whole block, out of the timetable. "
            "Only when unassigned_lessons_cost is soft or left out.";

    template <typename Context>
    static std::unique_ptr<UnassignMove> from(const Context& context) {
        if (!context.mayUnassign) return nullptr;
        return std::make_unique<UnassignMove>(context.calculator);
    }

    explicit UnassignMove(const DecomposedCalculator& calculator) : calculator_(calculator) {}

    const char* name() const override { return "unassign"; }
    bool may_unassign() const override { return true; }

    bool propose(const Timetable& table, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        int lesson = calculator_.violating_entity(rng);
        for (int attempt = 0; attempt < 8 && !removable(table, lesson); ++attempt)
            lesson = static_cast<int>(rng() % static_cast<std::uint64_t>(table.lessons.size()));
        if (!removable(table, lesson)) return false;

        // A block leaves as a whole: blockAdjacencyCost charges half a block.
        const int group = table.lessons[lesson].blockGroup;
        if (group < 0) {
            changes.push_back({lesson, -1});
            return true;
        }
        for (const int member : table.blockMembers[group]) {
            if (table.lessons[member].pinned) return false;  // the group cannot leave
            if (table.lessons[member].slot >= 0) changes.push_back({member, -1});
        }
        return true;
    }

private:
    static bool removable(const Timetable& table, int lesson) {
        return lesson >= 0 && !table.lessons[lesson].pinned && table.lessons[lesson].slot >= 0;
    }

    const DecomposedCalculator& calculator_;
};

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_UNASSIGN_MOVE_HPP
