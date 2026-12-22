#ifndef BA_SCORE_CONSTRAINT_MIXED_GENDER_ROOM_COST_HPP
#define BA_SCORE_CONSTRAINT_MIXED_GENDER_ROOM_COST_HPP

#include <algorithm>

#include "ba/score/constraint/common.hpp"

namespace ba {

// Hard, weight 1000: mixedGenderRoomCost — a male and a female patient in
// one SAME_GENDER room on the same night. Raw cost (one global total) = the
// summed shared nights over every opposite-gender pair of stays in one
// SAME_GENDER room, so 0 = every SAME_GENDER room holds one gender per night.
//
// Global because its pairs share a ROOM while the calculator's unit is a BED,
// and a room holds several beds. The total lives in the shared NightOccupancy
// (per-night counts of each gender in every SAME_GENDER room), which hears
// every join and leave itself, so this component is sent no change.
struct MixedGenderRoomCost final : optimaru::ContextGlobalConstraint<BedPlan, NightOccupancy> {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MixedGenderRoomCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("mixedGenderRoomCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().mixedPairs()); }
    bool supports_change_preview() const override { return true; }
    double change_preview_cost(const BedPlan&, int stay, int from, int to) const override {
        const optimaru::EntityMove move{stay, from, to};
        return static_cast<double>(context().mixedPairsAfter(&move, 1));
    }
    bool supports_batch_preview() const override { return true; }
    double batch_preview_cost(const BedPlan&, const optimaru::EntityMove* moves,
                              int count) const override {
        return static_cast<double>(context().mixedPairsAfter(moves, count));
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_MIXED_GENDER_ROOM_COST_HPP
