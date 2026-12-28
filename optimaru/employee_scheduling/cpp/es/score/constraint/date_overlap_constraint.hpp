#ifndef ES_SCORE_CONSTRAINT_DATE_OVERLAP_CONSTRAINT_HPP
#define ES_SCORE_CONSTRAINT_DATE_OVERLAP_CONSTRAINT_HPP

#include "es/score/constraint/assignment_constraint.hpp"

namespace es {

// Base of the three costs on dates (unavailable, undesired, desired): the minutes per (employee,
// shift) on the employee's date set, times a sign (-1 for the reward).
struct DateOverlapConstraint : GroupableAssignmentConstraint {
    DateOverlapConstraint(std::string name, double weight, optimaru::Level level,
                          std::set<DayIndex> Employee::* dates, double sign, bool perDay = false)
        : GroupableAssignmentConstraint(std::move(name), weight, level),
          dates_(dates),
          sign_(sign),
          perDay_(perDay) {}
    void on_reset(const EmployeeSchedule& s) override {
        shiftCount_ = static_cast<int>(s.shifts.size());
        minutes_.assign(s.employees.size() * s.shifts.size(), 0);
        for (std::size_t e = 0; e < s.employees.size(); ++e) {
            const std::set<DayIndex>& dates = s.employees[e].*dates_;
            if (dates.empty()) continue;
            for (std::size_t i = 0; i < s.shifts.size(); ++i) {
                const std::int32_t ov = static_cast<std::int32_t>(
                        ScoreCalculator::overlapWithDates(s.shifts[i], dates));
                // perDay: 1 for a matching shift instead of its minutes, comparable to costs that
                // count.
                minutes_[e * s.shifts.size() + i] = perDay_ ? (ov > 0 ? 1 : 0) : ov;
            }
        }
    }
    double cost(const EmployeeSchedule& s, int unit,
                const std::vector<int>& members) const override {
        const std::int32_t* row = minutes_.data() + static_cast<std::size_t>(unit) * shiftCount_;
        std::int64_t c = 0;
        for (int i : members)
            if (!s.shifts[i].pinned) c += row[i];  // pinned shifts are fixed context
        return sign_ * static_cast<double>(c);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const EmployeeSchedule& s, int unit, const std::vector<int>&,
                      int entity) const override {
        return memberDelta(s, unit, entity);
    }
    double memberDelta(const EmployeeSchedule& s, int unit, int entity) const {
        if (s.shifts[entity].pinned) return 0.0;
        return sign_ * minutes_[static_cast<std::size_t>(unit) * shiftCount_ + entity];
    }

private:
    std::set<DayIndex> Employee::* dates_;
    double sign_;
    bool perDay_;
    std::vector<std::int32_t> minutes_;  // (employee, shift) -> overlap minutes, or 0/1 if perDay
    int shiftCount_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_DATE_OVERLAP_CONSTRAINT_HPP
