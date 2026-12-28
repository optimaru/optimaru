#ifndef BS_SCORE_CONSTRAINT_BOARD_AREA_COST_HPP
#define BS_SCORE_CONSTRAINT_BOARD_AREA_COST_HPP

#include <cstdint>

#include "bs/score/constraint/common.hpp"

namespace bs {

// The board the boxes shipped are made of. Per box: its shipments * 2 (lw + lh + wh). It shares the
// soft level with the void volume, so the weight is the volume one unit of area is worth. Weight 0
// by default.
struct BoardAreaCost final : BsUnitConstraint {
    static constexpr double kDefaultWeight = 0.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BoardAreaCost(double weight = kDefaultWeight)
        : BsUnitConstraint("boardAreaCost", weight, kDefaultLevel) {}
    void on_reset(const BoxSizingProblem& problem) override { detail::requirePrepared(problem); }
    double cost(const BoxSizingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        std::int64_t quantity = 0;
        for (int parcel : members) quantity += problem.parcels[parcel].quantity;
        return static_cast<double>(quantity) * static_cast<double>(problem.boxArea[unit]);
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_BOARD_AREA_COST_HPP
