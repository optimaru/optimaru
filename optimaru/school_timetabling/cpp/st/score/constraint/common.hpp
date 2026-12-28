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

// ---------------------------------------------------------------------------
// The constraints
// ---------------------------------------------------------------------------
// The canonical constraints, one small component each on the engine's
// DecomposedObjective: what every solve is scored on. ScoreCalculator is the
// full recompute the default assembly is checked against.
//
// Naming: one header per constraint, <subject>_cost.hpp; the struct is
// <Subject>Cost and its registry name the struct name with a lower-case
// first letter ("teacherGapCost"), which Python sees as teacher_gap_cost
// (optimaru::python::python_name). That one name is the constraint's name in
// every layer: list_constraints(), constraint_info(), constraint_costs(),
// the specs, the CP-SAT plugins and the Timetable.penalties keys.
//
// Defaults: each component declares kDefaultWeight (in units of its level)
// and kDefaultLevel once, and takes the weight as its first constructor
// argument. The level and the weight are assembly-time metadata, not part of
// the cost: re-state them with ConstraintAssembly::weight / hard / soft /
// exponent / offset / clip (or the Python weight / level / exponent / offset /
// clip knobs), or write
// `component->level = optimaru::Level::Soft`. The two structural components
// (fixedSlotsCost, parallelGroupsCost) are not level-flippable.
//
// Unit choice: with the assignment shape the calculator's unit is the VALUE,
// i.e. one timeslot; members are the lessons currently assigned to it. What
// can be told from one slot (class/teacher conflicts, disallowed slots, room
// capacity, avoided / non-preferred periods) is a UnitConstraint, and
// everything whose state spans slots — per teacher, class, course or block
// group — a GlobalConstraint. All of them price a change and a swap before it
// is made. The ones about who is busy when read one shared context, Occupancy
// (occupancy.hpp), which hears each change once. Every metric goes through the
// ScoreCalculator building blocks (pairs/max0/gapOf/runExcessOf/
// blockViolation), so the default assembly reproduces the full recompute
// bit-for-bit (fixed slots and parallel groups hold by construction: pinned
// and merged lessons).
//
// A hard constraint also names the lessons behind its violations
// (violation_source()), which is where the guided moves start.
//
// The conventions every use case shares are described once: editing an
// assembly by name in optimaru/score/constraint/constraint_assembly.hpp; kDefaultWeight /
// kDefaultLevel, the registry names and the cost sign (positive = penalty, 0 =
// no violation) in docs/adding-a-cost.md.
//
// Every component requires ScoreCalculator::prepare(table) to have run (solve()
// and ScoreCalculator::score call it).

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

// The busy-period bit of a slot (bit = period - 1).
inline std::uint16_t periodBit(const Timetable& table, int slot) {
    return static_cast<std::uint16_t>(1U << (table.periodOfSlot[slot] - 1));
}

}  // namespace detail

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_COMMON_HPP
