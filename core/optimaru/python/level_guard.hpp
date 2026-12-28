// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_LEVEL_GUARD_HPP
#define OPTIMARU_PYTHON_LEVEL_GUARD_HPP

// The rules for a Python pick's knobs, free of pybind11 so that the engine tests can check them:
// which level is allowed (checked_level), which offset / clip (check_literal_offset), and how the
// knobs are applied to a component.

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace optimaru {
namespace python {

// The five knobs of one pick, already type-checked. A nullopt weight or level keeps the component's
// default. The other three are always applied; None reads as 1.0, 0.0 and true, as in the Python
// score() mirror.
struct Knobs {
    std::optional<double> weight;
    std::optional<Level> level;
    double exponent = 1.0;
    double offset = 0.0;
    bool clip = true;
};

// The Level a pick's name spells ("hard", "medium", "soft"), or nullopt.
inline std::optional<Level> level_named(std::string_view name) {
    for (const Level level : {Level::Hard, Level::Medium, Level::Soft}) {
        if (name == level_name(level)) return level;
    }
    return std::nullopt;
}

// Checks a pick's level against the component's reward / level_flippable flags and the domain's
// medium fold. Throws std::invalid_argument with the texts of _constraint.py _level:
//   constraint 'x': this use case has no medium level
//   constraint 'x' is a reward (raw cost <= 0) and cannot be hard
//   constraint 'x' is a reward (raw cost <= 0) and cannot be medium here, ...
//   constraint 'x' is always hard; level='soft' is not allowed
// `quoted_name` is the Python name as repr() spells it ("'x'"). `constraint` must still be at its
// default level.
inline Level checked_level(const ConstraintMetadata& constraint, Level wanted, MediumFold fold,
                           const std::string& quoted_name) {
    if (wanted == Level::Medium && !fold.has_medium()) {
        throw std::invalid_argument("constraint " + quoted_name +
                                    ": this use case has no medium level");
    }
    if (constraint.reward && wanted == Level::Hard) {
        throw std::invalid_argument("constraint " + quoted_name +
                                    " is a reward (raw cost <= 0) and cannot be hard");
    }
    if (constraint.reward && wanted == Level::Medium && fold.rounds_medium()) {
        throw std::invalid_argument("constraint " + quoted_name +
                                    " is a reward (raw cost <= 0) and cannot be medium here, "
                                    "where medium counts toward the hard score");
    }
    if (wanted != constraint.level && !constraint.level_flippable) {
        throw std::invalid_argument("constraint " + quoted_name + " is always " +
                                    level_name(constraint.level) + "; level='" +
                                    level_name(wanted) + "' is not allowed");
    }
    return wanted;
}

// The hard-0 rule; the other comments refer here. A level that counts toward the hard score
// (MediumFold::counts_toward_hard) refuses clip=False with a non-zero offset, because hard 0 must
// mean no violation: the literal formula also charges units without any violation, or rewards units
// below the offset, which could cancel another unit's violation.
//
// Call it once all of a pick's knobs are applied. Throws std::invalid_argument with the texts of
// _constraint.py _check_literal_offset:
//   constraint 'x': clip=False with a non-zero offset cannot be hard, because
//       hard 0 must mean no violation; use clip=True (a threshold) or another
//       level
//   constraint 'x': clip=False with a non-zero offset cannot be medium here,
//       where medium counts toward the hard score; use clip=True (a
//       threshold) or level='soft'
// The engine refuses the same states at reset (DecomposedObjective::validate_level,
// std::logic_error).
inline void check_literal_offset(const ConstraintMetadata& constraint, MediumFold fold,
                                 const std::string& quoted_name) {
    if (constraint.clip || constraint.offset == 0.0 || !fold.counts_toward_hard(constraint.level)) {
        return;
    }
    if (constraint.level == Level::Hard) {
        throw std::invalid_argument("constraint " + quoted_name +
                                    ": clip=False with a non-zero offset cannot be hard, because "
                                    "hard 0 must mean no violation; use clip=True (a threshold) or "
                                    "another level");
    }
    throw std::invalid_argument("constraint " + quoted_name +
                                ": clip=False with a non-zero offset cannot be medium here, where "
                                "medium counts toward the hard score; use clip=True (a threshold) "
                                "or level='soft'");
}

// Applies one pick's knobs to a component, then checks the result (check_literal_offset).
// `quoted_name` as for checked_level; `fold` is the domain's. Throws std::invalid_argument.
inline void restate_knobs(ConstraintMetadata& constraint, const Knobs& knobs, MediumFold fold,
                          const std::string& quoted_name) {
    if (knobs.level)
        constraint.set_level(checked_level(constraint, *knobs.level, fold, quoted_name));
    if (knobs.weight) constraint.set_weight(*knobs.weight);
    constraint.set_exponent(knobs.exponent);
    constraint.set_offset(knobs.offset);
    constraint.set_clip(knobs.clip);
    check_literal_offset(constraint, fold, quoted_name);
}

template <typename Solution>
void restate_knobs(ConstraintAssembly<Solution>& assembly, const std::string& name,
                   const Knobs& knobs, const std::string& quoted_name) {
    const ConstraintMetadata* constraint = assembly.find(name);
    if (constraint == nullptr) {
        throw std::invalid_argument("Constraint '" + name + "' is not in this assembly");
    }
    if (knobs.level) {
        assembly.level(name, checked_level(*constraint, *knobs.level, MediumFoldOf<Solution>::value,
                                           quoted_name));
    }
    if (knobs.weight) assembly.weight(name, *knobs.weight);
    assembly.exponent(name, knobs.exponent);
    assembly.offset(name, knobs.offset);
    assembly.clip(name, knobs.clip);
    check_literal_offset(*constraint, MediumFoldOf<Solution>::value, quoted_name);
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_LEVEL_GUARD_HPP
