// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_METADATA_HPP
#define OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_METADATA_HPP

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
#include "optimaru/score/constraint/cost_shaping.hpp"

namespace optimaru {

// The sign rule's exception. A constraint whose raw cost can be negative on
// the problem's data although it is not a reward (a signed objective, such as
// quadratic assignment's unvalidated cost matrices: raw_cost_can_be_negative) can
// no more count toward the hard score than a reward can, because a negative
// hard contribution cancels another violation and an infeasible solution
// could score hard 0. Whether it can be negative depends on the data, so the
// objective checks it at reset (DecomposedObjective::validate_level,
// on the level in effect, hard or a below_hard medium). constraint() is the
// registry name; what() names it. The Python bindings raise ValueError with
// message(python_name(constraint()), level()), word for word the text of the
// Python score() mirror (_constraint.py _check_signed), on every path that
// resets an objective (python/constraint_binding.hpp).
class SignedCostLevelError : public std::invalid_argument {
public:
    SignedCostLevelError(std::string constraint, Level level)
        : std::invalid_argument(text("Constraint '" + constraint + "'", level)),
          constraint_(std::move(constraint)),
          level_(level) {}

    const std::string& constraint() const noexcept { return constraint_; }
    Level level() const noexcept { return level_; }

    // The Python text, the constraint named the way the caller spells it.
    static std::string message(const std::string& constraint, Level level) {
        return text("constraint '" + constraint + "'", level);
    }

private:
    static std::string text(const std::string& who, Level level) {
        const std::string head = who + " can have a negative raw cost on this problem (a bonus) ";
        if (level == Level::Hard) return head + "and cannot be hard";
        return head + "and cannot be medium here, where medium counts toward the hard score";
    }

    std::string constraint_;
    Level level_;
};

// Assembly-time metadata of one constraint, shared by the unit and global
// bases. None of it is part of the cost: a component declares its defaults
// (static constexpr kDefaultWeight / kDefaultLevel, passed to the base
// constructor) and an assembler may re-state them (ConstraintAssembly
// weight/level/hard/soft/exponent) before the objective's next reset.
struct ConstraintMetadata {
    std::string name;
    double weight;  // in units of `level`
    Level level;
    // A reward's raw cost is <= 0 by design (a quantity to maximize, scored as
    // a negative penalty). It can never be hard: ConstraintAssembly::hard()
    // throws and the objective rejects a hard reward at reset.
    bool reward = false;
    // false = the default level is structural: hard()/soft() refuse to move
    // the constraint off it (re-stating the level it already has is fine).
    bool level_flippable = true;
    // Applied BEFORE the weight: contribution = weight * shape_cost(cost,
    // exponent, offset, clip), per unit for a UnitConstraint, on the total
    // for a global (see shape_cost above for the formula).
    double exponent = 1.0;
    // The shift of the shaping (any finite sign; 0 = none) and its mode
    // (clip = true the threshold, false the literal formula): see shape_cost
    // for the formula and python::check_literal_offset for the hard-0 rule,
    // which validate_level enforces at reset.
    double offset = 0.0;
    bool clip = true;
    // Display text for ONE instance of a parametrized constraint that a
    // domain may add several times under the same registry name
    // (employee-scheduling "dayPatternCost" for pattern "A,OFF,B"). Empty =
    // none: the registry name is the label. Never used for lookups: `name`
    // stays the registry name (the catalog, the Python name, the
    // ConstraintAssembly key). constraint_totals()/constraint_costs() report it.
    std::string label;
    // The weight and level the component was constructed with (its
    // kDefaultWeight / kDefaultLevel in every domain factory). The setters
    // below never change them, so constraint_costs() can report the default a
    // pick's weight=None / level=None means even after an assembler re-stated
    // the knobs (Python: the costs entries' default_weight / default_level).
    double default_weight;
    Level default_level;
    // true = this instance is a REPEAT of the first instance of its name in
    // the objective: the same component built with the same domain
    // parameters, so cost(), delta_cost() and piecewise_cost() return what
    // the first instance's return, and only the knobs above differ. The
    // objective then asks one of them and shapes the answer per instance
    // (DecomposedObjective, "Repeats share the raw cost"). Set by
    // ConstraintAssembly::add_repeats(), which the Python bindings use for
    // the second and later picks of a name; never set it on a component
    // whose parameters differ from the first instance's. Read for unit
    // constraints only: every global keeps its own aggregates.
    bool repeats_first = false;

    bool is_hard() const { return level == Level::Hard; }

    ConstraintMetadata(std::string constraint_name, double constraint_weight,
                       Level constraint_level)
        : name(std::move(constraint_name)),
          weight(constraint_weight),
          level(constraint_level),
          default_weight(constraint_weight),
          default_level(constraint_level) {}

    // Copying is how a wrapper component takes over everything its inner
    // component declares (employee-scheduling ScopedUnit):
    //   static_cast<ConstraintMetadata&>(*this) = *inner;
    ConstraintMetadata(const ConstraintMetadata&) = default;
    ConstraintMetadata(ConstraintMetadata&&) noexcept = default;
    ConstraintMetadata& operator=(const ConstraintMetadata&) = default;
    ConstraintMetadata& operator=(ConstraintMetadata&&) noexcept = default;

    // --- the knob rules, in ONE place ------------------------------------
    // Re-state a knob with the checks every client gets: ConstraintAssembly's
    // weight()/level()/hard()/soft()/exponent() call these, and so do the
    // Python bindings (python::apply_knobs) for a component a domain factory
    // builds outside any assembly (employee-scheduling addConstraintByName).
    // Each throws std::invalid_argument naming the constraint:
    //   set_weight    finite and >= 0, in units of the level
    //   set_level     a reward can never be Hard; a constraint whose
    //                level_flippable is false keeps its level (re-stating the
    //                level it already has is a no-op)
    //   set_exponent  finite and > 0
    //   set_offset    finite (any sign)
    //   set_clip      any bool
    void set_weight(double new_weight) {
        if (!std::isfinite(new_weight) || new_weight < 0.0) {
            throw std::invalid_argument("Constraint '" + name + "' weight must be finite and >= 0");
        }
        weight = new_weight;
    }
    void set_level(Level new_level) {
        if (new_level == level) return;
        if (new_level == Level::Hard && reward) {
            throw std::invalid_argument("Constraint '" + name +
                                        "' is a reward (raw cost <= 0) and cannot be hard");
        }
        if (!level_flippable) {
            throw std::invalid_argument("Constraint '" + name + "' is always " + level_name(level) +
                                        "; its level cannot be changed");
        }
        level = new_level;
    }
    void set_exponent(double new_exponent) {
        if (!std::isfinite(new_exponent) || new_exponent <= 0.0) {
            throw std::invalid_argument("Constraint '" + name +
                                        "' exponent must be finite and > 0");
        }
        exponent = new_exponent;
    }
    void set_offset(double new_offset) {
        if (!std::isfinite(new_offset)) {
            throw std::invalid_argument("Constraint '" + name + "' offset must be finite");
        }
        offset = new_offset;
    }
    void set_clip(bool new_clip) { clip = new_clip; }

protected:
    ~ConstraintMetadata() = default;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_METADATA_HPP
