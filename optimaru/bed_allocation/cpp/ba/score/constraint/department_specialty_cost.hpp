#ifndef BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_COST_HPP
#define BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Stays in a department that does not offer their specialty. Per bed: the nights of such stays.
struct DepartmentSpecialtyCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DepartmentSpecialtyCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("departmentSpecialtyCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        const int priority = stay.specialtyPriorityByDept[plan.rooms[roomIndex].department];
        return priority < 0 ? static_cast<double>(stay.nightCount()) : 0.0;
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_COST_HPP
