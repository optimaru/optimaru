#ifndef QAP_SCORE_CONSTRAINT_LOCATION_CAPACITY_COST_HPP
#define QAP_SCORE_CONSTRAINT_LOCATION_CAPACITY_COST_HPP

#include "qap/score/constraint/common.hpp"

namespace qap {

// Demand above a location's capacity. Per location: max(0, summed demand - capacity), 0 without a
// capacity. No delta: the engine recomputes the location, which has one member in a bijection.
struct LocationCapacityCost final : QapUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit LocationCapacityCost(double weight = kDefaultWeight)
        : QapUnitConstraint("locationCapacityCost", weight, kDefaultLevel) {}
    void on_reset(const QuadraticAssignmentProblem& problem) override {
        detail::requirePrepared(problem);
        scope_ = &problem.capacitatedLocations;
    }
    double cost(const QuadraticAssignmentProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.hasCapacity[unit]) return 0.0;
        std::int64_t demand = 0;
        for (int facility : members) demand += problem.demandOf[facility];
        const std::int64_t over = demand - problem.capacityOf[unit];
        return over > 0 ? static_cast<double>(over) : 0.0;
    }
    const std::vector<int>* scoped_units() const override { return scope_; }

private:
    const std::vector<int>* scope_ = nullptr;
};

}  // namespace qap

#endif  // QAP_SCORE_CONSTRAINT_LOCATION_CAPACITY_COST_HPP
