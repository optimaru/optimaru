#ifndef BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_PRIORITY_COST_HPP
#define BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_PRIORITY_COST_HPP

#include "ba/score/constraint/common.hpp"

namespace ba {

// Stays in a department that offers their specialty only at priority > 1. Per bed: the sum of
// (priority - 1) * nights. A department without the specialty costs nothing here:
// departmentSpecialtyCost charges it.
struct DepartmentSpecialtyPriorityCost final : PerStayRoomConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DepartmentSpecialtyPriorityCost(double weight = kDefaultWeight)
        : PerStayRoomConstraint("departmentSpecialtyPriorityCost", weight, kDefaultLevel) {}
    double roomCost(const BedPlan& plan, int roomIndex, int stayIndex) const override {
        const Stay& stay = plan.stays[stayIndex];
        const int priority = stay.specialtyPriorityByDept[plan.rooms[roomIndex].department];
        if (priority <= 1) return 0.0;
        return static_cast<double>((priority - 1) * stay.nightCount());
    }
};

}  // namespace ba

#endif  // BA_SCORE_CONSTRAINT_DEPARTMENT_SPECIALTY_PRIORITY_COST_HPP
