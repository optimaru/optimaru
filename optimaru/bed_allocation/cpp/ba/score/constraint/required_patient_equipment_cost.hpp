#ifndef BA_SCORE_CONSTRAINT_REQUIRED_PATIENT_EQUIPMENT_COST_HPP
#define BA_SCORE_CONSTRAINT_REQUIRED_PATIENT_EQUIPMENT_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Stays in a room that lacks a required piece of equipment. Per bed: the sum over such stays of
// nights * (required items the room does have). It counts what is there, unlike RequiredSkillCost,
// so a room with none of the items costs 0. The tests check this.
struct RequiredPatientEquipmentCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 50.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredPatientEquipmentCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("requiredPatientEquipmentCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        std::int64_t present = 0;
        for (const int equipmentId : stay.requiredEquipmentIds) {
            if (plan.roomHasEquipment(roomIndex, equipmentId)) ++present;
        }
        if (present >= static_cast<std::int64_t>(stay.requiredEquipmentIds.size())) return 0.0;
        return static_cast<double>(stay.nightCount() * present);
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_REQUIRED_PATIENT_EQUIPMENT_COST_HPP
