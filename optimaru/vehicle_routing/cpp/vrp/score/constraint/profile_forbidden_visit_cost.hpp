#ifndef VRP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_VISIT_COST_HPP
#define VRP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_VISIT_COST_HPP

#include "vrp/score/constraint/profile_visit_table.hpp"

namespace vrp {

// Hard, weight 1000: profileForbiddenVisitCost -- a vehicle serves a visit
// its profile may not serve (ProfileVisits::forbiddenVisitIndices): a
// technician without the skill a job needs, a truck too large for a street.
//
// Raw cost per vehicle = the visits on its route that its entry forbids; 0 =
// every vehicle serves only what it may (or nothing is forbidden). The
// weight is far above a typical lateness or overload, and leaving the visit
// unassigned costs only medium, so a visit that no vehicle may serve waits.
//
// Every solve scores it hard: the Python bindings add it at its defaults to a
// selection that holds no hard instance of it at a weight above 0
// (addAlwaysOnConstraints in constraints.hpp), and
// the operators that place visits from the plan (the group operators) skip
// a vehicle that forbids one of the visits they place.
struct ProfileForbiddenVisitCost final : detail::PerVehicleConstraint {
    // Reads no more of a vehicle than lists_alike compares (domain.hpp).
    bool tells_alike_lists_apart() const override { return false; }

    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ProfileForbiddenVisitCost(double weight = kDefaultWeight)
        : PerVehicleConstraint("profileForbiddenVisitCost", weight, kDefaultLevel) {}

    void on_reset(const VehicleRoutePlan& plan) override {
        table_.build(plan, detail::ProfileVisitTable::Kind::Forbidden);
        forbids_.assign(plan.profileVisits.size(), 0);
        for (std::size_t e = 0; e < plan.profileVisits.size(); ++e)
            forbids_[e] = plan.profileVisits[e].forbiddenVisitIndices.empty() ? 0 : 1;
        PerVehicleConstraint::on_reset(plan);  // the scope reads table_ and forbids_
    }

    double cost(const VehicleRoutePlan& p, int u, const std::vector<int>& m) const override {
        if (!table_.active() || detail::isPool(p, u)) return 0.0;
        return table_.count(u, m);
    }

    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_cost(const VehicleRoutePlan& p, int u, const optimaru::ListPiece* pieces,
                        int count, double& out) const override {
        out = !table_.active() || detail::isPool(p, u) ? 0.0 : table_.count(u, pieces, count);
        return true;
    }

protected:
    // A vehicle whose entry forbids nothing (or that has no entry) costs 0,
    // and so does every vehicle of a plan whose profiles forbid nothing.
    bool costsNothingOn(const Vehicle& vehicle) const override {
        if (!table_.active()) return true;
        const int entry = vehicle.profileVisitsIndex;
        return entry < 0 || forbids_[static_cast<std::size_t>(entry)] == 0;
    }

private:
    std::vector<char> forbids_;  // per profile visit entry: it forbids a visit
    detail::ProfileVisitTable table_;
};

}  // namespace vrp

#endif  // VRP_SCORE_CONSTRAINT_PROFILE_FORBIDDEN_VISIT_COST_HPP
