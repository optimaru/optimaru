#ifndef ST_MOVE_CUSTOM_SMART_CLASS_SWAP_MOVE_HPP
#define ST_MOVE_CUSTOM_SMART_CLASS_SWAP_MOVE_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "st/score/constraint/common.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/utils/random.hpp"

namespace st::canon {

// Swaps a lesson with the best of up to `candidateCount` random others of its class. Such swaps
// never add a class conflict.
//
// While a hard constraint is violated it makes one plain move of a violating lesson instead (75% a
// change to an allowed slot, 25% a swap within the class): speed counts more there than the best of
// k.
class SmartClassSwapMove final : public optimaru::BatchMove<Timetable> {
public:
    static constexpr const char* kSetting = "smart_class_swap";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "the best of k swaps of a lesson with others of its class. While a hard "
            "constraint is violated, one plain move of a violating lesson instead.";

    template <typename Context>
    static std::unique_ptr<SmartClassSwapMove> from(const Context& context) {
        return std::make_unique<SmartClassSwapMove>(
                context.lessonsOfClass, context.classOf, context.allowedSlots,
                context.config.smart_class_swap_candidates, context.calculator);
    }

    SmartClassSwapMove(std::vector<std::vector<int>> lessonsOfClass, std::vector<int> classOf,
                       std::shared_ptr<std::vector<std::vector<int>>> allowedSlots,
                       int candidateCount, const DecomposedCalculator& calculator)
        : lessonsOfClass_(std::move(lessonsOfClass)),
          classOf_(std::move(classOf)),
          allowedSlots_(std::move(allowedSlots)),
          candidateCount_(std::max(1, candidateCount)),
          calculator_(calculator) {}

    const char* name() const override { return "smartClassSwap"; }

    int candidates(const Timetable& table, std::mt19937_64& rng) override {
        const auto lessonCount = static_cast<std::uint64_t>(table.lessons.size());
        if (lessonCount < 2) return 0;
        const bool violated = calculator_.names_violations();
        seed_ = violated ? calculator_.violating_entity(rng) : -1;
        for (int attempt = 0; attempt < 8 && !movable(table, seed_); ++attempt)
            seed_ = static_cast<int>(rng() % lessonCount);
        if (!movable(table, seed_)) return 0;
        swaps_ = !violated || optimaru::random_unit(rng) < 0.25;
        movesAlone_ = violated;
        return violated ? 1 : candidateCount_;
    }

    bool propose(const Timetable& table, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int slot = table.lessons[seed_].slot;
        if (swaps_) {
            const std::vector<int>& mates = lessonsOfClass_[classOf_[seed_]];
            for (int attempt = 0; attempt < (movesAlone_ ? 8 : 3); ++attempt) {
                const int mate = mates[rng() % mates.size()];
                if (!movable(table, mate) || table.lessons[mate].slot == slot) continue;
                changes.push_back({seed_, table.lessons[mate].slot});
                changes.push_back({mate, slot});
                return true;
            }
        }
        if (!movesAlone_) return false;
        const std::vector<int>& slots = (*allowedSlots_)[seed_];
        if (slots.empty()) return false;
        const int value = slots[rng() % slots.size()];
        if (value == slot) return false;
        changes.push_back({seed_, value});
        return true;
    }

private:
    static bool movable(const Timetable& table, int lesson) {
        return lesson >= 0 && !table.lessons[lesson].pinned;
    }

    std::vector<std::vector<int>> lessonsOfClass_;
    std::vector<int> classOf_;
    std::shared_ptr<std::vector<std::vector<int>>> allowedSlots_;
    int candidateCount_;
    const DecomposedCalculator& calculator_;
    // Shared by the candidates of a step.
    int seed_ = -1;
    bool swaps_ = true;        // may swap the seed with a classmate
    bool movesAlone_ = false;  // may move the seed alone
};

}  // namespace st::canon

#endif  // ST_MOVE_CUSTOM_SMART_CLASS_SWAP_MOVE_HPP
