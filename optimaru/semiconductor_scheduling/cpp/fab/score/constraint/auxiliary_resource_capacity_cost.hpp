#ifndef FAB_SCORE_CONSTRAINT_AUXILIARY_RESOURCE_CAPACITY_COST_HPP
#define FAB_SCORE_CONSTRAINT_AUXILIARY_RESOURCE_CAPACITY_COST_HPP

#include "fab/score/constraint/common.hpp"

namespace fab {

// Use of an operator, reticle, fixture or transporter beyond its capacity. Per resource: the
// time-integrated excess over its capacity of the assignments that require it. An operation that
// lists a resource twice uses it twice.
struct AuxiliaryResourceCapacityCost final : ScheduleViewConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr Term kTerm = Term::AuxiliaryResourceCapacityCost;

    explicit AuxiliaryResourceCapacityCost(double weight = kDefaultWeight)
        : ScheduleViewConstraint("auxiliaryResourceCapacityCost", weight, kDefaultLevel, kTerm) {}

    // `users` has one entry per listing.
    static std::int64_t resourceCost(const SemiconductorSchedule& schedule, int resource,
                                     const PlacementList& users, std::vector<std::int64_t>* items) {
        const AuxiliaryResource& r =
                schedule.auxiliaryResources[static_cast<std::size_t>(resource)];
        return terms::emit(items, terms::overloadArea(users, r.capacity));
    }
};

}  // namespace fab

#endif  // FAB_SCORE_CONSTRAINT_AUXILIARY_RESOURCE_CAPACITY_COST_HPP
