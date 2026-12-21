// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_MEMBER_CHANGE_GLOBAL_CONSTRAINT_HPP
#define OPTIMARU_SCORE_CONSTRAINT_MEMBER_CHANGE_GLOBAL_CONSTRAINT_HPP

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/calculation/objective.hpp"
#include "optimaru/score/levels.hpp"
#include "optimaru/score/constraint/global_constraint.hpp"

namespace optimaru {

// A GlobalConstraint of an assignment-shaped solution that keeps its
// aggregates from joins and leaves alone: the objective hands every one of
// them to on_member_changed (inside a batch too, and the inverse writes of a
// rolled-back move), so an exactly reversible aggregate stays consistent and
// no unit is ever diffed for it. on_unit_changed is therefore unreachable.
template <typename Solution>
struct MemberChangeGlobalConstraint : GlobalConstraint<Solution> {
    using GlobalConstraint<Solution>::GlobalConstraint;

    bool supports_member_change() const final { return true; }
    void on_unit_changed(const Solution& /*solution*/, int /*unit*/,
                         const std::vector<int>& /*members*/) final {
        // A sequence-shaped solution reports list edits unit by unit, to
        // every global: this base cannot serve one.
        static_assert(SolutionTraits<Solution>::shape == Shape::Assignment,
                      "MemberChangeGlobalConstraint is for assignment-shaped solutions");
        throw std::logic_error(this->name +
                               ": on_unit_changed is unreachable (member-change fast path)");
    }
    void on_member_changed(const Solution& solution, int unit, const std::vector<int>& members,
                           int entity, bool joined) override = 0;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_MEMBER_CHANGE_GLOBAL_CONSTRAINT_HPP
