#ifndef FL_SCORE_CONSTRAINT_FACILITY_SETUP_COST_HPP
#define FL_SCORE_CONSTRAINT_FACILITY_SETUP_COST_HPP

#include "fl/score/constraint/common.hpp"

namespace fl {

// The setup cost of every facility with at least one consumer. A consumer changes it only as the
// first or the last one there, so no change of one consumer closes a facility with several; hence
// CloseFacilityMove.
struct FacilitySetupCost final : FlUnitConstraint {
    static constexpr double kDefaultWeight = 2.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit FacilitySetupCost(double weight = kDefaultWeight)
        : FlUnitConstraint("facilitySetupCost", weight, kDefaultLevel) {}
    void on_reset(const FacilityLocationProblem& problem) override {
        detail::requirePrepared(problem);
    }
    double cost(const FacilityLocationProblem& problem, int unit,
                const std::vector<int>& members) const override {
        return members.empty() ? 0.0 : static_cast<double>(problem.facilities[unit].setupCost);
    }
    bool cost_is_constant_time() const override { return true; }
    bool supports_delta() const override { return true; }
    double delta_cost(const FacilityLocationProblem& problem, int unit,
                      const std::vector<int>& members, int entity) const override {
        const bool alone = members.empty() || (members.size() == 1 && members.front() == entity);
        return alone ? static_cast<double>(problem.facilities[unit].setupCost) : 0.0;
    }
    bool supports_change_preview() const override { return true; }
    bool supports_batch_preview() const override { return true; }
    double batch_delta_cost(const FacilityLocationProblem& problem, int unit,
                            const std::vector<int>& members,
                            const optimaru::UnitBatch& batch) const override {
        const int before = static_cast<int>(members.size());
        const int after = before - batch.left_count + batch.joined_count;
        return static_cast<double>(problem.facilities[unit].setupCost) *
               ((after > 0 ? 1 : 0) - (before > 0 ? 1 : 0));
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_FACILITY_SETUP_COST_HPP
