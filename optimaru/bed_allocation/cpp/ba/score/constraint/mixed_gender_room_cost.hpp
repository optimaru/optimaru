#ifndef BA_SCORE_CONSTRAINT_MIXED_GENDER_ROOM_COST_HPP
#define BA_SCORE_CONSTRAINT_MIXED_GENDER_ROOM_COST_HPP

#include <algorithm>

#include "ba/score/constraint/common.hpp"

namespace ba {

// Men and women in one SAME_GENDER room on the same night. One total: the shared nights over every
// mixed-gender pair in such a room. Global, because a unit is a bed and a room has several.
// NightOccupancy keeps the total, so this component is sent no change.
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
