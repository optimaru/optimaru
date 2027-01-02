#ifndef ST_MOVE_CUSTOM_REASSIGN_MOVE_HPP
#define ST_MOVE_CUSTOM_REASSIGN_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"

namespace st::canon {

// Puts an unassigned lesson back, at the best of up to `candidateCount` placements. Only when
// lessons may stay unassigned. Unassigned lessons do not show up in violating_entity(), and a
// change move tries one random slot, which clashes in a full timetable.
//
// A block goes back as a whole, on consecutive periods of one day: blockAdjacencyCost charges a
// half-placed one.
//
// Without it too many lessons stay out: only a random change would put one back.
class ReassignMove final : public optimaru::BatchMove<Timetable> {
public:
    static constexpr const char* kSetting = "reassign";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "puts an unassigned lesson back, at the best of reassign_candidates "
            "slots. Only when unassigned_lessons_cost is soft or left out. Without it, lessons "
            "that unassign takes out hardly come back.";

    template <typename Context>
    static std::unique_ptr<ReassignMove> from(const Context& context) {
        if (!context.mayUnassign) return nullptr;
        return std::make_unique<ReassignMove>(context.allowedSlots,
                                              context.config.reassign_candidates);
    }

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
    // An unassigned lesson that is not pinned, from a random start and after at most 64 looks; -1 =
    // none found.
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

    // One placement: an allowed slot, or consecutive allowed periods of one day for a block.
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

#endif  // ST_MOVE_CUSTOM_REASSIGN_MOVE_HPP
