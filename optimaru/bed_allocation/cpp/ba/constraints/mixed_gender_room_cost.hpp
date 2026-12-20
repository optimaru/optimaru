#ifndef BA_CONSTRAINTS_MIXED_GENDER_ROOM_COST_HPP
#define BA_CONSTRAINTS_MIXED_GENDER_ROOM_COST_HPP

#include <algorithm>

#include "ba/constraints/common.hpp"

namespace ba {

// Hard, weight 1000: mixedGenderRoomCost — a male and a female patient in
// one SAME_GENDER room on the same night. Raw cost (one global total) = the
// summed shared nights over every opposite-gender pair of stays in one
// SAME_GENDER room, so 0 = every SAME_GENDER room holds one gender per night.
//
// Global because its pairs share a ROOM while the calculator's unit is a BED,
// and a room holds several beds. The total lives in the shared NightOccupancy
// (per-night counts of each gender in every SAME_GENDER room), which hears
// every join and leave itself, so this component is sent no change.
struct MixedGenderRoomCost final : optimaru::GlobalConstraint<BedPlan> {
    static constexpr double kDefaultWeight = 1000.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MixedGenderRoomCost(double weight = kDefaultWeight)
        : GlobalConstraint("mixedGenderRoomCost", weight, kDefaultLevel) {}
    MixedGenderRoomCost(const MixedGenderRoomCost&) = delete;
    MixedGenderRoomCost& operator=(const MixedGenderRoomCost&) = delete;

    const char* shared_context_key() const override { return kNightOccupancyKey; }
    std::unique_ptr<optimaru::SharedConstraintContext> create_shared_context() const override {
        return std::make_unique<NightOccupancy>();
    }
    void bind_shared_context(optimaru::SharedConstraintContext& context) override {
        nights_ = static_cast<NightOccupancy*>(&context);
    }
    bool notified_through_context() const override { return true; }

    void reset(const BedPlan& plan, const std::vector<std::vector<int>>& /*members*/) override {
        detail::requirePrepared(plan);
        nights_->resetOnce(plan);
    }
    // Unreachable: the context hears the changes (notified_through_context).
    void on_unit_changed(const BedPlan& /*plan*/, int /*unit*/,
                         const std::vector<int>& /*members*/) override {
        throw std::logic_error(name +
                               ": on_unit_changed is unreachable (the context hears changes)");
    }
    double cost() const override { return static_cast<double>(nights_->mixedPairs()); }

private:
    NightOccupancy* nights_ = nullptr;
};

}  // namespace ba

#endif  // BA_CONSTRAINTS_MIXED_GENDER_ROOM_COST_HPP
