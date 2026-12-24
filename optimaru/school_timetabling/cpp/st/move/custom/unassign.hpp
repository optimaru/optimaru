#ifndef ST_MOVE_CUSTOM_UNASSIGN_HPP
#define ST_MOVE_CUSTOM_UNASSIGN_HPP

#include <cstdint>
#include <random>
#include <vector>

#include "st/score/constraint/common.hpp"
#include "optimaru/move/custom/batch_move.hpp"

namespace st::canon {

// Unassign move (only registered when the assembly demotes
// unassignedLessonsCost to soft): take one assigned lesson out of the
// timetable. The assignment move mix only ever draws values from [0, slotCount), so
// without this operator "leave it unassigned" is not a choice the search can
// make — demoting unassignedLessonsCost to soft would change the score of a
// solution the search can never reach, and the run would come back with every
// lesson placed and hard violations instead. The opposite direction is
// ReassignMove.
//
// Seeded on a hard-violating lesson when there is one, because that is where
// unassigning pays: hard beats soft lexicographically, so dropping a lesson
// that carries a violation is an improvement on its own, and
// unassignedLessonsCost's soft weight (UnassignedLessonsCost::kSoftWeight,
// 10000 against soft terms of 1~30) is what makes the search put it back as
// soon as a conflict-free slot opens up.
class UnassignMove final : public optimaru::BatchMove<Timetable> {
public:
    explicit UnassignMove(const DecomposedCalculator& calculator) : calculator_(calculator) {}

    const char* name() const override { return "unassign"; }
    bool may_unassign() const override { return true; }

    bool propose(const Timetable& table, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        int lesson = calculator_.violating_entity(rng);
        for (int attempt = 0; attempt < 8 && !removable(table, lesson); ++attempt)
            lesson = static_cast<int>(rng() % static_cast<std::uint64_t>(table.lessons.size()));
        if (!removable(table, lesson)) return false;

        // A block (consecutive periods) leaves as a whole or not at all: half a
        // block is not a block, and blockAdjacencyCost prices it as such.
        // Taking the group out together is what keeps "drop it" reachable for
        // block lessons at all.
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
    // Pinned lessons are fixed slots and never move; an already
    // unassigned lesson has nothing to remove.
    static bool removable(const Timetable& table, int lesson) {
        return lesson >= 0 && !table.lessons[lesson].pinned && table.lessons[lesson].slot >= 0;
    }

    const DecomposedCalculator& calculator_;
};

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_UNASSIGN_HPP
