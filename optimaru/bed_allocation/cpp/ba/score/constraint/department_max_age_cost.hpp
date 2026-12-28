#ifndef BA_SCORE_CONSTRAINT_DEPARTMENT_MAX_AGE_COST_HPP
#define BA_SCORE_CONSTRAINT_DEPARTMENT_MAX_AGE_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Patients above the maximum age of their department. Per bed: the nights of such stays (no maximum
// = 0).
struct DepartmentMaxAgeCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit DepartmentMaxAgeCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("departmentMaxAgeCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        const Department& department = plan.departments[plan.rooms[roomIndex].department];
        if (!department.maximumAge || stay.patientAge <= *department.maximumAge) return 0.0;
        return static_cast<double>(stay.nightCount());
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_DEPARTMENT_MAX_AGE_COST_HPP
