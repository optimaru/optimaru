#ifndef BA_SCORE_CONSTRAINT_MALE_IN_FEMALE_ROOM_COST_HPP
#define BA_SCORE_CONSTRAINT_MALE_IN_FEMALE_ROOM_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Men in a FEMALE_ONLY room. Per bed: the nights of its male stays when the room is one.
struct MaleInFemaleRoomCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 50.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit MaleInFemaleRoomCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("maleInFemaleRoomCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        if (stay.patientGender != Gender::MALE ||
            plan.rooms[roomIndex].genderLimitation != GenderLimitation::FEMALE_ONLY) {
            return 0.0;
        }
        return static_cast<double>(stay.nightCount());
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_MALE_IN_FEMALE_ROOM_COST_HPP
