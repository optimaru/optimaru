#ifndef ES_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP
#define ES_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP

#include "es/score/constraint/common.hpp"

namespace es {

// The money the assigned shifts cost. Per shift: its entry in the matrix (employee name -> shift id
// -> money), else costPerHour * hours, else costPerShift. An entry may be negative. Without rates
// and matrix the cost is 0.
struct AssignmentCost final : EsUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;

    using CostMatrix = std::map<std::string, std::map<std::string, double>>;
    template <typename Params>
    static std::unique_ptr<AssignmentCost> from(const Params& params) {
        return std::make_unique<AssignmentCost>(kDefaultWeight, params.get("cost_per_hour", 0.0),
                                                params.get("cost_per_shift", 0.0),
                                                params.get("shift_costs", CostMatrix{}));
    }

    explicit AssignmentCost(double weight = kDefaultWeight, double costPerHour = 0.0,
                            double costPerShift = 0.0, CostMatrix matrix = {})
        : EsUnitConstraint("assignmentCost", weight, kDefaultLevel),
          costPerHour_(costPerHour),
          costPerShift_(costPerShift),
          matrix_(std::move(matrix)) {}
    void on_reset(const EmployeeSchedule& s) override {
        shiftCount_ = static_cast<int>(s.shifts.size());
        table_.assign(s.employees.size() * s.shifts.size(), 0.0);
        for (std::size_t e = 0; e < s.employees.size(); ++e) {
            const auto row = matrix_.find(s.employees[e].name);
            const std::map<std::string, double>* overrides =
                    row != matrix_.end() ? &row->second : nullptr;
            for (std::size_t i = 0; i < s.shifts.size(); ++i) {
                const Shift& shift = s.shifts[i];
                double c = costPerShift_;
                if (costPerHour_ > 0.0) {
                    c = costPerHour_ * static_cast<double>(shift.end - shift.start) / 60.0;
                }
                if (overrides != nullptr) {
                    const auto entry = overrides->find(shift.id);
                    if (entry != overrides->end()) c = entry->second;
                }
                table_[e * s.shifts.size() + i] = c;
            }
        }
    }
    double cost(const EmployeeSchedule&, int unit, const std::vector<int>& members) const override {
        const double* row = table_.data() + static_cast<std::size_t>(unit) * shiftCount_;
        double c = 0;
        for (int i : members) c += row[i];
        return c;
    }
    bool sums_member_facts() const override { return true; }
    double delta_cost(const EmployeeSchedule&, int unit, const std::vector<int>&,
                      int entity) const override {
        return table_[static_cast<std::size_t>(unit) * shiftCount_ + entity];
    }

private:
    double costPerHour_, costPerShift_;
    CostMatrix matrix_;
    std::vector<double> table_;  // (employee, shift) -> money
    int shiftCount_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_ASSIGNMENT_COST_HPP
