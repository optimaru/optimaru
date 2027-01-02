#ifndef ES_SCORE_CONSTRAINT_UNASSIGNED_SHIFTS_COST_HPP
#define ES_SCORE_CONSTRAINT_UNASSIGNED_SHIFTS_COST_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// The number of shifts without an employee. Global, because an open shift belongs to no employee:
// it keeps a total of the assigned ones.
struct UnassignedShiftsCost final : EsGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;
    static constexpr bool kInDefaults = false;

    explicit UnassignedShiftsCost(double weight = kDefaultWeight)
        : EsGlobalConstraint("unassignedShiftsCost", weight, kDefaultLevel) {}
    void reset(const EmployeeSchedule& s,
               const std::vector<std::vector<int>>& members_per_unit) override {
        shiftCount_ = static_cast<long>(s.shifts.size());
        counts_.assign(members_per_unit.size(), 0);
        assigned_ = 0;
        for (std::size_t u = 0; u < members_per_unit.size(); ++u) {
            counts_[u] = static_cast<long>(members_per_unit[u].size());
            assigned_ += counts_[u];
        }
    }
    void on_unit_changed(const EmployeeSchedule&, int unit,
                         const std::vector<int>& members) override {
        const long n = static_cast<long>(members.size());
        assigned_ += n - counts_[unit];
        counts_[unit] = n;
    }
    bool supports_member_change() const override { return true; }
    void on_member_changed(const EmployeeSchedule& s, int unit, const std::vector<int>& members,
                           int, bool) override {
        on_unit_changed(s, unit, members);
    }
    double cost() const override { return static_cast<double>(shiftCount_ - assigned_); }

private:
    std::vector<long> counts_;
    long shiftCount_ = 0;
    long assigned_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_UNASSIGNED_SHIFTS_COST_HPP
