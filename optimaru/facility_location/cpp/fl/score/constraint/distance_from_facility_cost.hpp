#ifndef FL_SCORE_CONSTRAINT_DISTANCE_FROM_FACILITY_COST_HPP
#define FL_SCORE_CONSTRAINT_DISTANCE_FROM_FACILITY_COST_HPP

#include "fl/score/constraint/common.hpp"

namespace fl {

// Soft, weight 6: distanceFromFacilityCost — the meters every assigned
// consumer stands from its facility, times the consumer's distanceWeight
// (1 by default; a volume or trips per period make it volume x distance).
// Raw cost per facility = the summed weighted distance of its consumers,
// each term rounded to an integer (0 for an unused facility).
//
// A pure sum of per-member terms, so the exact delta is one precomputed matrix
// lookup: the calculator maintains it incrementally in O(1) per move.
struct DistanceFromFacilityCost final : FlUnitConstraint {
    static constexpr double kDefaultWeight = 6.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DistanceFromFacilityCost(double weight = kDefaultWeight)
        : FlUnitConstraint("distanceFromFacilityCost", weight, kDefaultLevel) {}
    void on_reset(const FacilityLocationProblem& problem) override {
        detail::requirePrepared(problem);
    }
    double cost(const FacilityLocationProblem& problem, int unit,
                const std::vector<int>& members) const override {
        std::int64_t meters = 0;
        for (int consumer : members) meters += problem.weightedDistanceOf(consumer, unit);
        return static_cast<double>(meters);
    }
    bool sums_member_facts() const override { return true; }
    double delta_cost(const FacilityLocationProblem& problem, int unit,
                      const std::vector<int>& /*members*/, int entity) const override {
        return static_cast<double>(problem.weightedDistanceOf(entity, unit));
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_DISTANCE_FROM_FACILITY_COST_HPP
