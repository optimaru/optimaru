#ifndef VRP_SCORE_CONSTRAINT_LATE_CURVE_COST_HPP
#define VRP_SCORE_CONSTRAINT_LATE_CURVE_COST_HPP

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>

#include "vrp/score/constraint/route_sums.hpp"

namespace vrp {

// A lateness curve per visit: raw cost per vehicle = the sum over its visits
// of curve(late minutes), the late minutes as maxEndTimeCost counts them
// (lateMinutesAt). maxEndTimeCost is the curve f(m) = m; a curve weighs
// lateness the way the problem does, f(m) = m * m for the sum of squares,
// a scaled exponential, a fixed charge per late visit (f(m) = 1). The curve
// is asked only for a late visit (m >= 1); a visit on time adds nothing. It
// may capture parameters (a scale, free minutes, a cap). It must return the
// same value for the same minutes, and keep a route's sum within int64: cap
// a curve that grows fast (a cube, an exponential) at a delay that cannot
// occur. A component holds one curve, and a name per curve keeps several
// apart in one assembly.
//
// Not in the default set: an assembly adds it (ConstraintAssembly::emplace).
// Previewed from the shared sums like maxEndTimeCost: the candidate route's
// timing pass adds the curve up on the visits it times one by one and reads
// it from the lists' schedules where their times are kept, so the preview
// stays O(pieces) for a route on time. Up to LateCurves::kMax curves an
// assembly are previewed so; past that, and on a plan with breaks or with
// several windows on a visit, the written-out route is walked.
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
        // At weight 0 the component is never asked: it takes no curve slot
        // and adds nothing to the timing pass. (A pick repeated at a weight
        // then walks the route through cost(), as past LateCurves::kMax.)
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

#endif  // VRP_SCORE_CONSTRAINT_LATE_CURVE_COST_HPP
