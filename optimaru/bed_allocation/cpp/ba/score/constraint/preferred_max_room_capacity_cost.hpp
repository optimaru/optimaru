#ifndef BA_SCORE_CONSTRAINT_PREFERRED_MAX_ROOM_CAPACITY_COST_HPP
#define BA_SCORE_CONSTRAINT_PREFERRED_MAX_ROOM_CAPACITY_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Patients in a larger room than they prefer. Per bed: the nights of the stays whose preferred
// maximum is below the room's capacity (no preference = 0).
struct PreferredMaxRoomCapacityCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 8.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit PreferredMaxRoomCapacityCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("preferredMaxRoomCapacityCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        if (!stay.patientPreferredMaximumRoomCapacity ||
            *stay.patientPreferredMaximumRoomCapacity >= plan.rooms[roomIndex].capacity) {
            return 0.0;
        }
        return static_cast<double>(stay.nightCount());
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_PREFERRED_MAX_ROOM_CAPACITY_COST_HPP
