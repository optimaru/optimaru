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

// Thrown at reset for a constraint whose raw cost can be negative on this problem's data
// (raw_cost_can_be_negative) on a level that counts toward the hard score: a negative hard
// contribution could cancel a violation and make an infeasible solution look feasible. constraint()
// is the registry name. The Python bindings raise ValueError with message(...), which must stay
// word for word the text of _constraint.py _check_signed.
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

// What the unit and global bases share and no cost reads. A component declares its defaults (static
// constexpr kDefaultWeight / kDefaultLevel); an assembler may change them (ConstraintAssembly)
// before the objective's next reset.
struct ConstraintMetadata {
    std::string name;
    double weight;  // in units of `level`
    Level level;
    // A quantity to maximize, scored as a negative penalty: its raw cost is <= 0. It can never be
    // hard.
    bool reward = false;
    // false = the default level cannot be changed.
    bool level_flippable = true;
    // Applied before the weight: weight * shape_cost(cost, exponent, offset, clip), per unit for a
    // UnitConstraint, on the total for a global (cost_shaping.hpp).
    double exponent = 1.0;
    // The shift of the shaping (any finite sign; 0 = none) and its mode: clip = true the threshold,
    // false the literal formula (shape_cost). With clip false a level that counts toward the hard
    // score needs offset 0 (python::check_literal_offset).
    double offset = 0.0;
    bool clip = true;
    // Display text for one instance of a constraint added several times under one name (a
    // "dayPatternCost" for the pattern "A,OFF,B"). Empty = the registry name. Never used for
    // lookups.
    std::string label;
    // What the component was constructed with. The setters never change these: weight=None /
    // level=None of a Python pick mean them.
    double default_weight;
    Level default_level;
    // This instance is the first instance of its name again, with the same domain parameters and
    // only other knobs, so the objective computes the raw cost once for both (DecomposedObjective,
    // "Repeats share the raw cost"). Set by ConstraintAssembly::add_repeats(). Read for unit
    // constraints only.
    bool repeats_first = false;

    bool is_hard() const { return level == Level::Hard; }

    ConstraintMetadata(std::string constraint_name, double constraint_weight,
                       Level constraint_level)
        : name(std::move(constraint_name)),
          weight(constraint_weight),
          level(constraint_level),
          default_weight(constraint_weight),
          default_level(constraint_level) {}

    // For a wrapper component that takes over everything its inner one declares:
    //   static_cast<ConstraintMetadata&>(*this) = *inner;
    ConstraintMetadata(const ConstraintMetadata&) = default;
    ConstraintMetadata(ConstraintMetadata&&) noexcept = default;
    ConstraintMetadata& operator=(const ConstraintMetadata&) = default;
    ConstraintMetadata& operator=(ConstraintMetadata&&) noexcept = default;

    // The knob rules, for ConstraintAssembly and the Python bindings (python::apply_knobs) alike.
    // Each throws std::invalid_argument naming the constraint:
    //   set_weight    finite and >= 0, in units of the level
    //   set_level     a reward can never be Hard; with level_flippable false the level stays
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
