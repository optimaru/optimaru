#ifndef BA_SCORE_CONSTRAINT_DEPARTMENT_MIN_AGE_COST_HPP
#define BA_SCORE_CONSTRAINT_DEPARTMENT_MIN_AGE_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Patients below the minimum age of their department. Per bed: the nights of such stays (no minimum
// = 0).
struct DepartmentMinAgeCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 100.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit DepartmentMinAgeCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("departmentMinAgeCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        const Department& department = plan.departments[plan.rooms[roomIndex].department];
        if (!department.minimumAge || stay.patientAge >= *department.minimumAge) return 0.0;
        return static_cast<double>(stay.nightCount());
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_DEPARTMENT_MIN_AGE_COST_HPP
