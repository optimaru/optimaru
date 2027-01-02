#ifndef VRP_SCORE_CONSTRAINT_LATE_CURVE_HPP
#define VRP_SCORE_CONSTRAINT_LATE_CURVE_HPP

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// A cost per late visit as a function of its late minutes. Per vehicle: the sum over its visits of
// curve(m), with m as maxEndTimeCost counts it: f(m) = m * m for squares, f(m) = 1 for a fixed
// charge. The curve is asked only for m >= 1, must return the same value for the same minutes, and
// must keep a route's sum within int64 (cap one that grows fast). One component holds one curve;
// give each its own name.
//
// It needs a curve, so it is no constraint of the catalog: add it with ConstraintAssembly::emplace.
// Previews read the shared sums, like maxEndTimeCost, for up to LateCurves::kMax curves; past that,
// and on a plan with breaks or several windows on a visit, they walk the written-out route.
struct LateCurveCost final : detail::SummedUnitConstraint {
    using Curve = std::function<std::int64_t(std::int64_t lateMinutes)>;

    bool tells_alike_lists_apart() const override { return false; }

    LateCurveCost(std::string name, Curve curve, double weight = 1.0,
                  optimaru::Level level = optimaru::Level::Soft)
        : SummedUnitConstraint(std::move(name), weight, level), curve_(std::move(curve)) {
        if (!curve_) throw std::invalid_argument("LateCurveCost '" + this->name + "' has no curve");
    }

    void on_reset(const VehicleRoutePlan& plan) override {
        SummedUnitConstraint::on_reset(plan);
        // At weight 0 the component is never asked, so it takes no curve slot.
        term_ = weight != 0.0 ? sums_->addLateCurve(&apply, this) : -1;
    }

    bool piecewise_cost(const VehicleRoutePlan& plan, int unit, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        if (detail::isPool(plan, unit)) {
            out = 0.0;
            return true;
        }
        std::int64_t sum = 0;
        if (term_ < 0 || !sums_->lateCurve(unit, pieces, count, term_, sum)) return false;
        out = static_cast<double>(sum);
        return true;
    }
    int preview_term() const override { return term_; }

    double cost(const VehicleRoutePlan& plan, int unit,
                const std::vector<int>& members) const override {
        if (detail::isPool(plan, unit)) return 0.0;
        std::int64_t sum = 0;
        detail::walkRoute(plan, unit, members, [&](int visitIndex, Seconds arrival) {
            const Seconds over = plan.visits[visitIndex].overrun(arrival);
            if (over > 0) sum += curve_((over + 59) / 60);
        });
        return static_cast<double>(sum);
    }

private:
    static std::int64_t apply(std::int64_t lateMinutes, const void* self) {
        return static_cast<const LateCurveCost*>(self)->curve_(lateMinutes);
    }

    Curve curve_;
    int term_ = -1;  // the shared sums' term for the curve, -1 before a reset or past kMax
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_LATE_CURVE_HPP
