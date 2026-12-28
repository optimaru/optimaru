#ifndef QAP_SCORE_CONSTRAINT_FLOW_DISTANCE_COST_HPP
#define QAP_SCORE_CONSTRAINT_FLOW_DISTANCE_COST_HPP

#include <cstdint>
#include <vector>

#include "qap/score/constraint/common.hpp"

namespace qap {

// The quadratic objective. One total: the sum over assigned facilities a, b of flows[a][b] *
// distances[loc a][loc b], a == b included. Flows and distances may be negative, and so may the
// total (a bonus). With a negative entry the constraint cannot be hard (SignedCostLevelError).
//
// Keeps its own copy of the locations. A facility f at location l contributes
//   sum over assigned g != f of
//       flows[f][g] * distances[l][loc g] + flows[g][f] * distances[loc g][l]
//   + flows[f][f] * distances[l][l].
// The total depends only on that copy, so it is exact in the middle of a swap too, with two
// facilities on one location. O(n) per join, leave or move.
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
    // The contribution at `to_unit` minus the one at `from_unit`, in one pass instead of two.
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
