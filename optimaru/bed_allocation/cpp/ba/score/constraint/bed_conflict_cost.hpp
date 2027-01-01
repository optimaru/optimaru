#ifndef BA_SCORE_CONSTRAINT_BED_CONFLICT_COST_HPP
#define BA_SCORE_CONSTRAINT_BED_CONFLICT_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Two stays in one bed on the same night. Per bed: the shared nights summed over every pair of its
// stays. "No bed" is never charged. A stay that joins or leaves costs its overlap with the others,
// read from NightOccupancy in O(nights).
struct BedConflictCost final : BaUnitConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BedConflictCost(double weight = kDefaultWeight)
        : BaUnitConstraint("bedConflictCost", weight, kDefaultLevel) {}
    void on_reset(const BedPlan& plan) override {
        detail::requirePrepared(plan);
        beds_.reset(plan);
        nights_->reset_once(plan);
    }
    const char* shared_context_key() const override { return NightOccupancy::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<NightOccupancy>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        nights_ = &optimaru::shared_context_as<NightOccupancy>(context);
    }
    const std::vector<int>* scoped_units() const override { return beds_.units(); }
    double cost(const BedPlan& plan, int unit, const std::vector<int>& members) const override {
        if (!detail::isRealBed(plan, unit)) return 0.0;
        std::int64_t nights = 0;
        for (std::size_t a = 0; a < members.size(); ++a) {
            const Stay& first = plan.stays[members[a]];
            for (std::size_t b = a + 1; b < members.size(); ++b)
                nights += first.sameNightCount(plan.stays[members[b]]);
        }
        return static_cast<double>(nights);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const BedPlan& plan, int unit, const std::vector<int>& /*members*/,
                      int entity) const override {
        if (!detail::isRealBed(plan, unit)) return 0.0;
        return static_cast<double>(nights_->othersInBed(unit, entity));
    }

    bool supports_change_preview() const override { return true; }
    bool supports_batch_preview() const override { return true; }
    double batch_delta_cost(const BedPlan& plan, int unit, const std::vector<int>& /*members*/,
                            const optimaru::UnitBatch& batch) const override {
        if (!detail::isRealBed(plan, unit)) return 0.0;
        return static_cast<double>(nights_->bedNightsChange(unit, batch));
    }

private:
    detail::RealBeds beds_;
    NightOccupancy* nights_ = nullptr;
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_BED_CONFLICT_COST_HPP
