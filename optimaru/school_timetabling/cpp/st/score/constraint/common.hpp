#ifndef ST_SCORE_CONSTRAINT_COMMON_HPP
#define ST_SCORE_CONSTRAINT_COMMON_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "st/model/canonical_domain.hpp"
#include "st/score/calculation/canonical_score_calculator.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace st::canon {

// What the canonical constraints share. A unit is a time slot and its members are the lessons on
// it. Costs that one slot tells are unit constraints; costs over several slots (per teacher, class,
// course or block) are globals with one total. The costs of classes, teachers and rooms read one
// shared context, Occupancy (occupancy.hpp).
//
// Every component needs ScoreCalculator::prepare(table) to have run. A hard one also names the
// lessons behind its violations (violation_source()), which the guided moves draw from. How to
// write one: docs/adding-a-cost.md.

using DecomposedCalculator = optimaru::DecomposedObjective<Timetable>;
using ConstraintAssembly = optimaru::ConstraintAssembly<Timetable>;
using CanonUnitConstraint = optimaru::UnitConstraint<Timetable>;

namespace detail {

inline void requirePrepared(const Timetable& table) {
    if (!table.prepared) {
        throw std::logic_error(
                "st::canon constraints require "
                "ScoreCalculator::prepare(table) first");
    }
}

// The bit of a slot's period in a busy mask.
inline std::uint16_t periodBit(const Timetable& table, int slot) {
    return static_cast<std::uint16_t>(1U << (table.periodOfSlot[slot] - 1));
}

}  // namespace detail

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_COMMON_HPP
