#ifndef BS_SCORE_CONSTRAINT_BOX_COST_HPP
#define BS_SCORE_CONSTRAINT_BOX_COST_HPP

#include <cstdint>

#include "bs/score/constraint/common.hpp"

namespace bs {

// What the boxes shipped cost. Per box: its shipments * its cost. It shares the soft level with the
// void volume, so the weight is the volume one unit of cost is worth.
struct BoxCost final : BsUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit BoxCost(double weight = kDefaultWeight)
        : BsUnitConstraint("boxCost", weight, kDefaultLevel) {}
    void on_reset(const BoxSizingProblem& problem) override { detail::requirePrepared(problem); }
    // The shipments are summed as a whole number first, which gives the same double as
    // ScoreCalculator::score.
    double cost(const BoxSizingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        std::int64_t quantity = 0;
        for (int parcel : members) quantity += problem.parcels[parcel].quantity;
        return static_cast<double>(quantity) * problem.boxes[unit].cost;
    }
};

}  // namespace bs

#endif  // BS_SCORE_CONSTRAINT_BOX_COST_HPP
