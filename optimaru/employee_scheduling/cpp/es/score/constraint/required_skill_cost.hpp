#ifndef ES_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
#define ES_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP

#include "es/score/constraint/assignment_constraint.hpp"

namespace es {

// Hard, weight 1: requiredSkillCost. Raw cost per employee = the number of
// its assigned, non-pinned shifts whose required skill it lacks (1 per
// shift), so 0 = every such shift is staffed by a holder of its skill.
struct RequiredSkillCost final : GroupableAssignmentConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredSkillCost(double weight = kDefaultWeight)
        : GroupableAssignmentConstraint("requiredSkillCost", weight, kDefaultLevel) {}
    void on_reset(const EmployeeSchedule& s) override {
        shiftCount_ = static_cast<int>(s.shifts.size());
        miss_.assign(s.employees.size() * s.shifts.size(), 0);
        for (std::size_t e = 0; e < s.employees.size(); ++e) {
            const std::uint64_t mask = s.employees[e].skillMask;
            for (std::size_t i = 0; i < s.shifts.size(); ++i) {
                miss_[e * s.shifts.size() + i] = (s.shifts[i].requiredSkillBit != 0 &&
                                                  (mask & s.shifts[i].requiredSkillBit) == 0)
                                                         ? 1
                                                         : 0;  // bit 0 == no skill requirement
            }
        }
    }
    double cost(const EmployeeSchedule& s, int unit,
                const std::vector<int>& members) const override {
        const std::uint8_t* row = miss_.data() + static_cast<std::size_t>(unit) * shiftCount_;
        double c = 0;
        for (int i : members)
            if (!s.shifts[i].pinned) c += row[i];  // pinned = settled history, not re-judged
        return c;
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const EmployeeSchedule& s, int unit, const std::vector<int>&,
                      int entity) const override {
        return memberDelta(s, unit, entity);
    }
    double memberDelta(const EmployeeSchedule& s, int unit, int entity) const {
        if (s.shifts[entity].pinned) return 0.0;
        return miss_[static_cast<std::size_t>(unit) * shiftCount_ + entity];
    }

private:
    std::vector<std::uint8_t> miss_;  // (employee, shift) -> lacks the skill
    int shiftCount_ = 0;
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
