#ifndef BA_SCORE_CONSTRAINT_BED_CONFLICT_COST_HPP
#define BA_SCORE_CONSTRAINT_BED_CONFLICT_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Hard, weight 1000: bedConflictCost — two stays in one bed on the same
// night. Raw cost per bed = the summed shared nights over every pair of its
// stays, so 0 = no bed is double-booked on any night (the "no bed" sentinel
// is never charged).
//
// A sum over the pairs INSIDE one unit, so the exact delta of one stay
// joining or leaving is its overlap with the other occupants: the nights the
// shared NightOccupancy counts in the bed, O(nights) (the context hears the
// change before the constraints).
struct BedConflictCost final : BaUnitConstraint {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit BedConflictCost(double weight = kDefaultWeight)
        : BaUnitConstraint("bedConflictCost", weight, kDefaultLevel) {}
    void on_reset(const BedPlan& plan) override {
        detail::requirePrepared(plan);
        beds_.reset(plan);
        nights_->resetOnce(plan);
    }
    const char* shared_context_key() const override { return NightOccupancy::kKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<NightOccupancy>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        nights_ = &optimaru::shared_context_as<NightOccupancy>(context);
    }
    // The real beds; the sentinel is no bed (detail::RealBeds).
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
