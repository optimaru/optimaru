#ifndef QAP_SCORE_CONSTRAINT_FLOW_DISTANCE_COST_HPP
#define QAP_SCORE_CONSTRAINT_FLOW_DISTANCE_COST_HPP

#include <cstdint>
#include <vector>

#include "qap/score/constraint/common.hpp"

namespace qap {

// Soft, weight 1: flowDistanceCost — the quadratic objective. Raw cost = sum
// over assigned facilities a, b of flows[a][b] * distances[loc a][loc b],
// including a == b (the diagonal term flows[a][a] * distances[l][l]); on a
// bijection this is the sum over location pairs i, j of
// distances[i][j] * flows[p_i][p_j]. One number for the whole assignment (a
// GlobalConstraint, so the exponent shapes the total). Flows and distances are
// not validated >= 0, so the total may be negative (scored as a bonus). When
// either matrix holds a negative entry, raw_cost_can_be_negative() says so, and
// the calculator refuses the instance on the hard level
// (SignedCostLevelError); without one, the total is >= 0.
//
// Member-change fast path with its own location mirror: a facility f leaving
// location l retracts contrib(f, l), then leaves the mirror; joining enters the
// mirror, then adds contrib(f, l), where
//   contrib(f, l) = sum over assigned g != f of
//                   flows[f][g] * distances[l][loc g] + flows[g][f] * distances[loc g][l]
//                 + flows[f][f] * distances[l][l].
// The total is a function of the mirror alone, so the transient states inside
// a swap (two facilities on one location) stay exact. A facility that moves
// from one location to another (on_member_moved) is one O(n) pass,
// contrib(f, to) - contrib(f, from) over the same mirror, so a swap is two
// passes; a lone leave or join is one.
struct FlowDistanceCost final : QapMemberChangeGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit FlowDistanceCost(double weight = kDefaultWeight)
        : QapMemberChangeGlobalConstraint("flowDistanceCost", weight, kDefaultLevel) {}
    void reset(const QuadraticAssignmentProblem& problem,
               const std::vector<std::vector<int>>& members_per_unit) override {
        detail::requirePrepared(problem);
        location_.assign(static_cast<std::size_t>(problem.facilityCount()), -1);
        for (std::size_t location = 0; location < members_per_unit.size(); ++location) {
            for (int facility : members_per_unit[location])
                location_[facility] = static_cast<int>(location);
        }
        total_ = 0;
        const int n = problem.facilityCount();
        for (int a = 0; a < n; ++a) {
            if (location_[a] < 0) continue;
            for (int b = 0; b < n; ++b) {
                if (location_[b] >= 0)
                    total_ += problem.flowOf(a, b) * problem.distanceOf(location_[a], location_[b]);
            }
        }
    }
    void on_member_changed(const QuadraticAssignmentProblem& problem, int unit,
                           const std::vector<int>& /*members*/, int entity, bool joined) override {
        if (joined) {
            location_[entity] = unit;
            total_ += contribution(problem, entity, unit);
        } else {
            total_ -= contribution(problem, entity, unit);
            location_[entity] = -1;
        }
    }
    // A facility that moves from one location to another: what it adds at
    // `to_unit` minus what it added at `from_unit`, the other facilities
    // where they stand, in one pass over them instead of two.
    void on_member_moved(const QuadraticAssignmentProblem& problem, int entity, int from_unit,
                         const std::vector<int>& /*from_members*/, int to_unit,
                         const std::vector<int>& /*to_members*/) override {
        std::int64_t change =
                problem.flowOf(entity, entity) *
                (problem.distanceOf(to_unit, to_unit) - problem.distanceOf(from_unit, from_unit));
        const int n = problem.facilityCount();
        for (int other = 0; other < n; ++other) {
            const int at = location_[other];
            if (other == entity || at < 0) continue;
            change += problem.flowOf(entity, other) * (problem.distanceOf(to_unit, at) -
                                                       problem.distanceOf(from_unit, at)) +
                      problem.flowOf(other, entity) *
                              (problem.distanceOf(at, to_unit) - problem.distanceOf(at, from_unit));
        }
        total_ += change;
        location_[entity] = to_unit;
    }
    double cost() const override { return static_cast<double>(total_); }
    bool raw_cost_can_be_negative(const QuadraticAssignmentProblem& problem) const override {
        return detail::hasNegative(problem.flows) || detail::hasNegative(problem.distances);
    }

private:
    std::int64_t contribution(const QuadraticAssignmentProblem& problem, int facility,
                              int location) const {
        std::int64_t sum =
                problem.flowOf(facility, facility) * problem.distanceOf(location, location);
        const int n = problem.facilityCount();
        for (int other = 0; other < n; ++other) {
            const int at = location_[other];
            if (other == facility || at < 0) continue;
            sum += problem.flowOf(facility, other) * problem.distanceOf(location, at) +
                   problem.flowOf(other, facility) * problem.distanceOf(at, location);
        }
        return sum;
    }

    std::vector<int> location_;  // per facility, the mirror of the members
    std::int64_t total_ = 0;
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_FLOW_DISTANCE_COST_HPP
