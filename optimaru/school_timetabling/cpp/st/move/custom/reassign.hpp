#ifndef ST_MOVE_CUSTOM_REASSIGN_HPP
#define ST_MOVE_CUSTOM_REASSIGN_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"

namespace st::canon {

// Re-assign move — the way back in, and the reason partial solving converges
// at all (only registered together with UnassignMove).
//
// Dropping is easy to steer: a lesson that carries a hard violation is a hot
// lesson, so the guidance points straight at it. Coming back has no such signal
// — unassignedLessonsCost is a global constraint, so an unassigned lesson never
// shows up in violating_entity(), and once the search reaches hard 0 (which the
// relaxed model does almost immediately, by dropping) nothing points at the
// lessons waiting outside. The builtin change move can place them, but it draws
// one random allowed slot: on a dense timetable that lands on a conflict almost
// every time and the step is rejected, so the run ends with far more unassigned
// than the instance requires.
//
// This operator closes that loop: seed on an UNASSIGNED lesson and evaluate up
// to `candidateCount` placements, keeping the best (the SmartClassSwapMove
// best-of-k pattern). Blocks move as a unit — a whole
// consecutive run on one day — because blockAdjacencyCost prices a half-placed
// block as a violation, so putting one member back alone would never survive.
class ReassignMove final : public optimaru::BatchMove<Timetable> {
public:
    ReassignMove(std::shared_ptr<std::vector<std::vector<int>>> allowedSlots, int candidateCount)
        : allowedSlots_(std::move(allowedSlots)), candidateCount_(std::max(1, candidateCount)) {}

    const char* name() const override { return "reassign"; }

    int candidates(const Timetable& table, std::mt19937_64& rng) override {
        lesson_ = seedUnassigned(table, rng);
        return lesson_ < 0 ? 0 : candidateCount_;
    }

    bool propose(const Timetable& table, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int group = table.lessons[lesson_].blockGroup;
        for (int attempt = 0; attempt < 3; ++attempt) {
            if (drawPlacement(table, group, rng, changes)) return true;
        }
        return false;
    }

private:
    // An unassigned, movable lesson. The walk starts at a random lesson and is
    // bounded: when almost everything is placed it finds no candidate and the
    // operator yields its turn (cheap).
    static int seedUnassigned(const Timetable& table, std::mt19937_64& rng) {
        const int lessonCount = static_cast<int>(table.lessons.size());
        if (lessonCount == 0) return -1;
        const int start = static_cast<int>(rng() % static_cast<std::uint64_t>(lessonCount));
        const int probes = std::min(lessonCount, 64);
        for (int i = 0; i < probes; ++i) {
            const int lesson = (start + i) % lessonCount;
            if (table.lessons[lesson].slot < 0 && !table.lessons[lesson].pinned) return lesson;
        }
        return -1;
    }

    // One candidate placement. A loose lesson takes one allowed slot; a block
    // group takes a consecutive run on one day, which is the only shape
    // blockAdjacencyCost accepts.
    bool drawPlacement(const Timetable& table, int group, std::mt19937_64& rng,
                       std::vector<optimaru::EntityChange>& out) const {
        out.clear();
        if (group < 0) {
            const std::vector<int>& slots = (*allowedSlots_)[lesson_];
            if (slots.empty()) return false;
            out.push_back({lesson_, slots[rng() % slots.size()]});
            return true;
        }

        const std::vector<int>& members = table.blockMembers[group];
        const int size = static_cast<int>(members.size());
        if (size == 0 || table.maxPeriod < size) return false;
        for (int member : members) {
            if (table.lessons[member].pinned || table.lessons[member].slot >= 0)
                return false;  // the group is not fully out: leave it alone
        }
        const int day =
                static_cast<int>(rng() % static_cast<std::uint64_t>(std::max(1, table.dayCount)));
        const int start = 1 + static_cast<int>(rng() % static_cast<std::uint64_t>(std::max(
                                                               1, table.maxPeriod - size + 1)));
        for (int i = 0; i < size; ++i) {
            const int slot = table.slotAt(day, start + i);
            if (slot < 0 || !Timetable::slotAllowed(table.lessons[members[i]], slot)) return false;
            out.push_back({members[i], slot});
        }
        return true;
    }

    std::shared_ptr<std::vector<std::vector<int>>> allowedSlots_;
    int candidateCount_;
    int lesson_ = -1;  // the step's seed
};

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_REASSIGN_HPP
