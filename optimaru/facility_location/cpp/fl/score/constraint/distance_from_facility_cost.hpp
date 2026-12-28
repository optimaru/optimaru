#ifndef FL_SCORE_CONSTRAINT_DISTANCE_FROM_FACILITY_COST_HPP
#define FL_SCORE_CONSTRAINT_DISTANCE_FROM_FACILITY_COST_HPP

#include "fl/score/constraint/common.hpp"

namespace fl {

// Meters from each consumer to its facility, times its distanceWeight. Per facility: the sum over
// its consumers, each term rounded to an integer. A sum of facts of the problem, so the engine
// reads a move from its table (sums_member_facts).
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
