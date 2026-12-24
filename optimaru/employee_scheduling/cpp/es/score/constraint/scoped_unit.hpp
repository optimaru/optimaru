#ifndef ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP
#define ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP

#include "es/score/constraint/common.hpp"
#include "es/score/constraint/row_rules.hpp"

namespace es {

// Rule scope: restrict any unit constraint to a subset of workers and/or
// shifts. The caller resolves worker/shift ids or tags to engine indices before
// solving; this wrapper honours them. Orthogonal to each constraint's logic —
// no per-constraint code changes needed.
//
//   worker scope: the constraint is skipped entirely for out-of-scope workers
//                 (their cost contribution is 0).
//   shift scope:  only in-scope shifts are counted (members are filtered
//                 before the inner cost runs).
//
// hasWorker / hasShift say whether a dimension is scoped at all; a scoped
// dimension with an empty list means nobody / no shift. Indices are resolved
// against the solution order by the caller and are taken as given: a list may
// name an index twice (two tags of one person) or one that is out of range.
// on_reset expands them to constant-time masks, so an index named twice
// counts once and one out of range is ignored.
//
// The inner constraint keeps its own cost/delta_cost, and the wrapper passes its
// delta support on: where the inner cost is a sum over the member shifts
// (sums_member_facts) so is the scoped one, and it joins the calculator's fact
// table; any other inner delta gets the members in scope as its row, so it must
// read the unit's other shifts through `members` alone. Scoped constraints stay
// out of the shared-context fast paths (those virtuals keep their nullptr
// defaults here): inner constraints that use a shared context (e.g.
// DayPatternCost) fall back to their own local context when none is bound.
//
// The wrapper takes over ALL of the inner component's metadata — registry
// name, weight, level, reward, level_flippable, exponent, label — so a scoped
// reward stays a reward (hard() refused) and the knobs a caller re-states
// afterwards (python::apply_knobs on the ScopedUnit) see the inner defaults.
// The inner component's own knobs are never read again: the calculator
// weighs the wrapper.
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

    // A worker-scoped constraint can only be non-zero for the workers it lists
    // (cost() returns 0 for every other unit), so expose that scope: the
    // calculator then skips it when re-costing all the workers it can't touch.
    // Without a worker scope it may apply to any unit -> nullptr ("all").
    // The list goes out as the caller gave it: the calculator reads it as a
    // set, so a worker named twice is evaluated once.
    const std::vector<int>* scoped_units() const override {
        return hasWorker_ ? &workerIdx_ : nullptr;
    }

    // Both scopes keep the inner delta contract: a shift out of scope is worth
    // nothing, and one in scope what it is worth among the members in scope.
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
    // The inner rule for the workers in scope. RowRules has no shift scope, so
    // a constraint that counts only some shifts describes nothing.
    void describe_row(const EmployeeSchedule& s, int unit, int horizon,
                      RowRules& rules) const override {
        if (hasShift_ || (hasWorker_ && !workerMask_[unit])) return;
        if (const auto* inner = dynamic_cast<const DescribesRow*>(inner_.get()))
            inner->describe_row(s, unit, horizon, rules);
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_SCOPED_UNIT_HPP
