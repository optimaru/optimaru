#ifndef ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP
#define ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// Limits a unit constraint to some employees (the others cost 0) or some shifts (the others are not
// counted).
//
// hasWorker / hasShift say whether there is a limit; an empty list then means nobody or no shift.
// The caller resolves the indices. One named twice counts once, one out of range is ignored.
//
// Deltas are passed on: an inner cost that sums facts of the shifts still joins the calculator's
// fact table, and any other inner delta gets only the members in scope, so it must read the unit's
// other shifts through `members` alone. The shared context is not passed on: DayPatternCost then
// uses one of its own.
//
// The wrapper takes over all metadata of the inner component (name, weight, level, reward,
// exponent, label), and only the wrapper's is read: a scoped reward still refuses hard.
struct ScopedUnit final : EsUnitConstraint, DescribesRow {
    std::unique_ptr<EsUnitConstraint> inner_;
    bool hasWorker_;
    bool hasShift_;
    std::vector<int> workerIdx_;
    std::vector<int> shiftIdx_;
    std::vector<std::uint8_t> workerMask_;
    std::vector<std::uint8_t> shiftMask_;
    mutable std::vector<int> inScope_;  // delta_cost()'s row, kept for its memory

    ScopedUnit(std::unique_ptr<EsUnitConstraint> inner, std::vector<int> workerIdx,
               std::vector<int> shiftIdx, bool hasWorker, bool hasShift)
        : EsUnitConstraint(inner->name, inner->weight, inner->level),
          inner_(std::move(inner)),
          hasWorker_(hasWorker),
          hasShift_(hasShift),
          workerIdx_(std::move(workerIdx)),
          shiftIdx_(std::move(shiftIdx)) {
        static_cast<optimaru::ConstraintMetadata&>(*this) = *inner_;
    }

    void on_reset(const EmployeeSchedule& s) override {
        inner_->on_reset(s);
        if (hasWorker_) {
            workerMask_.assign(s.employees.size(), 0);
            for (int i : workerIdx_)
                if (i >= 0 && i < static_cast<int>(s.employees.size())) workerMask_[i] = 1;
        }
        if (hasShift_) {
            shiftMask_.assign(s.shifts.size(), 0);
            for (int i : shiftIdx_)
                if (i >= 0 && i < static_cast<int>(s.shifts.size())) shiftMask_[i] = 1;
        }
    }

    double cost(const EmployeeSchedule& s, int unit,
                const std::vector<int>& members) const override {
        if (hasWorker_ && !workerMask_[unit]) return 0.0;
        if (!hasShift_) return inner_->cost(s, unit, members);
        std::vector<int> filtered;
        filtered.reserve(members.size());
        for (int i : members)
            if (shiftMask_[i]) filtered.push_back(i);
        return inner_->cost(s, unit, filtered);
    }

    // The employees this can cost anything for, so that the calculator skips the others; nullptr =
    // all.
    const std::vector<int>* scoped_units() const override {
        return hasWorker_ ? &workerIdx_ : nullptr;
    }

    // A shift out of scope costs nothing, one in scope what it costs among the members in scope.
    bool supports_delta() const override { return inner_->supports_delta(); }
    bool sums_member_facts() const override { return inner_->sums_member_facts(); }
    double delta_cost(const EmployeeSchedule& s, int unit, const std::vector<int>& members,
                      int entity) const override {
        if (hasWorker_ && !workerMask_[unit]) return 0.0;
        if (!hasShift_ || inner_->sums_member_facts()) {
            return hasShift_ && !shiftMask_[entity] ? 0.0
                                                    : inner_->delta_cost(s, unit, members, entity);
        }
        if (!shiftMask_[entity]) return 0.0;
        inScope_.clear();
        for (int i : members)
            if (shiftMask_[i]) inScope_.push_back(i);
        return inner_->delta_cost(s, unit, inScope_, entity);
    }
    // RowRules has no shift scope, so with one nothing is described.
    void describe_row(const EmployeeSchedule& s, int unit, int horizon,
                      RowRules& rules) const override {
        if (hasShift_ || (hasWorker_ && !workerMask_[unit])) return;
        if (const auto* inner = dynamic_cast<const DescribesRow*>(inner_.get()))
            inner->describe_row(s, unit, horizon, rules);
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP
