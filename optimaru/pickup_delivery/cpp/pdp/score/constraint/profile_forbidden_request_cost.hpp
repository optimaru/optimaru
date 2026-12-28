#ifndef PDP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_REQUEST_COST_HPP
#define PDP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_REQUEST_COST_HPP

#include "pdp/score/constraint/profile_request_table.hpp"

namespace pdp {

// Stops of requests on a vehicle whose profile entry forbids them
// (ProfileRequests::forbiddenRequestIndices). Per vehicle: the number of such stops, so a whole
// request costs 2.
//
// Every solve from Python scores it hard (addAlwaysOnConstraints in constraints.hpp), and the
// request operators never place a request on a vehicle that forbids it. A request that no vehicle
// may carry stays unassigned, which costs only medium.
struct ProfileForbiddenRequestCost final : detail::PerVehicleConstraint {
    static constexpr double kDefaultWeight = static_cast<double>(ScoreCalculator::kCouplingPenalty);
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ProfileForbiddenRequestCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("profileForbiddenRequestCost", weight, kDefaultLevel) {}

    void on_reset(const PdpRoutePlan& plan) override {
        table_.build(plan, detail::ProfileRequestTable::Kind::Forbidden);
        PerVehicleConstraint::on_reset(plan);
    }

    double cost(const PdpRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (!table_.active() || detail::isPool(p, u)) return 0.0;
        return table_.count(u, m);
    }

    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const PdpRoutePlan& p, int u, const optimaru::ListPiece* pieces, int count,
                        double& out) const override {
        out = !table_.active() || detail::isPool(p, u) ? 0.0 : table_.count(u, pieces, count);
        return true;
    }

protected:
    bool costsNothingOn(const Vehicle& /*vehicle*/) const override { return !table_.active(); }

private:
    detail::ProfileRequestTable table_;
};

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_REQUEST_COST_HPP
