// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_CONSTRAINT_BINDING_HPP
#define OPTIMARU_PYTHON_CONSTRAINT_BINDING_HPP

// ---------------------------------------------------------------------------
// Python constraint binding
// ---------------------------------------------------------------------------
// The pybind11 side of the declarative cost function: what every use case's
// `bindings.cpp` needs to turn a list of Python constraint specs into a
// ConstraintAssembly. The engine itself does not depend on pybind11 — this
// header lives under the engine's include tree only because every package's
// setup.py already puts that directory on the include path, and it is
// pulled in by bindings.cpp alone, never by a C++ target.
//
//   ConstraintAssembly assembly = python::apply_constraints(
//       [&] { return defaultConstraints(); }, constraints);   // or (problem)
//   assembly.into(objective);
//
//   python::bind_constraints<Solution>(m, "problem", [] { return defaultConstraints(); });
//   // -> <pkg>._core.constraint_costs(), list_constraints(), constraint_info()
//   //    and ConstraintInfo
//
// A domain whose factory builds components outside any assembly (a rule
// list, employee-scheduling addConstraintByName) re-states each component's
// knobs with python::apply_knobs(component, pick, shownName, fold) and reports its
// wider catalog with the three-argument bind_constraint_info (see there).
//
// The domain builds its own default assembly and hands it over, so the fact
// that `defaultConstraints()` takes a problem in one use case, weights in
// another and nothing in the rest never reaches this header.
//
// bind_constraint_info() also registers the module's translator for the
// engine's ContributionOverflowError (levels.hpp, rule 1), so every package
// raises it as OverflowError naming the constraint by its Python name, word
// for word as the Python score() mirror does (and SignedCostLevelError as its
// ValueError), and the private test seam
// `<pkg>._core._fail_worker_thread_start(index)` (see bind_worker_thread_seam).

#include <pybind11/pybind11.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/constraint/constraint_assembly.hpp"
#include "optimaru/score/constraint/disruption_cost.hpp"
#include "optimaru/solver_config.hpp"
#include "optimaru/utils/worker_threads.hpp"
#include "optimaru/python/level_guard.hpp"
#include "optimaru/python/names.hpp"
#include "optimaru/python/solver_config.hpp"  // seconds_to_millis, bind_config_copy

namespace optimaru {
namespace python {

namespace py = pybind11;

// python_name() (names.hpp) is the one mapping between the C++ registry name
// and the Python name: facilityCapacityCost -> facility_capacity_cost.

// The TypeError text for a `hard` keyword on an add() binding that reads its
// other keywords as domain parameters (employee scheduling's
// DecomposedCalculator.add(), its only caller), where an unread keyword would
// otherwise be ignored: the level is the `level` knob. The text names add().
inline constexpr const char* kHardKeyword =
        "add() got an unexpected keyword argument 'hard'; use level='hard' or level='soft' "
        "(level=None keeps "
        "the default)";

// Refuses a `hard` keyword with kHardKeyword; call it first on the **kwargs
// of an add() binding that reads its keywords as domain parameters.
inline void refuse_hard_keyword(const py::kwargs& kwargs) {
    if (kwargs.contains("hard")) throw py::type_error(kHardKeyword);
}

// Python name -> the assembly's own name. Throws with the available names
// when nothing matches, so a typo cannot quietly leave the cost function as
// it was.
template <typename Solution>
std::string resolve_name(const ConstraintAssembly<Solution>& assembly, const std::string& wanted) {
    for (const std::string& name : assembly.names()) {
        if (python_name(name) == wanted) return name;
    }
    std::string known;
    for (const std::string& name : assembly.names()) {
        known += (known.empty() ? "" : ", ") + ("'" + python_name(name) + "'");
    }
    // The disruption constraint is in no assembly; apply_constraints builds it from its pick.
    known += (known.empty() ? "" : ", ") + std::string("'disruption_cost'");
    throw py::value_error("unknown constraint '" + wanted + "'; available: " + known);
}

// A pick whose name this build does not score may say why itself: a spec that has a
// `refuse_unscored()` method (optimaru/_constraint.py, EnterpriseConstraint: a constraint
// of another edition of the engine) raises its own error from it, in place of the "unknown
// constraint" text. Call it with the pick before looking its name up; a name the build
// scores never reaches the method, and a pick without one is left to that lookup.
inline void refuse_unscored(const py::handle& pick, bool scored) {
    if (scored || !py::hasattr(pick, "refuse_unscored")) return;
    pick.attr("refuse_unscored")();
}

// Extension point: constraints a build scores beyond its default assembly. The primary
// template adds nothing. A use case's bindings may specialize it for its assembly type, in a
// header `<ns>/ext/constraints.hpp` they include when it exists; apply_constraints asks it
// for every pick whose name the default assembly does not hold, before refusing the pick.
// add() builds the component of `pick` (its name, its domain parameters from
// `pick.params()`, at the component's default weight and level) into `into` and returns
// true, or returns false for a name it does not score. The pick's knobs are re-stated on it
// afterwards, like on a default component.
template <typename Assembly>
struct ConstraintExtension {
    static bool add(Assembly& /*into*/, const py::handle& /*pick*/) { return false; }
};

// Whether the assembly holds the Python name `wanted`.
template <typename Solution>
bool scores_name(const ConstraintAssembly<Solution>& assembly, const std::string& wanted) {
    for (const std::string& name : assembly.names()) {
        if (python_name(name) == wanted) return true;
    }
    return false;
}

// The constraint names a domain scores, in default-assembly order, spelled the
// way Python asks for them — what `list_constraints()` returns.
template <typename Solution>
std::vector<std::string> constraint_names(const ConstraintAssembly<Solution>& assembly) {
    std::vector<std::string> names;
    for (const std::string& name : assembly.names()) names.push_back(python_name(name));
    return names;
}

// The raw per-unit costs of an assembly, primed on a solution: what every
// constraint's cost() returned, before the weight, the exponent and the hard
// rounding.
//
// This is the whole engine-side half of `<pkg>.constraints.score()`. Turning
// those numbers into a score is weight/level/exponent arithmetic that does
// not depend on the domain OR on the search, so it lives in Python instead
// of here — one implementation, readable, and re-pricing an assembly costs no
// scoring pass at all.
//
// Returns {key: {"costs": [...], "weight": w, "exponent": e, "offset": o,
//                "clip": bool, "global": bool,
//                "level": "hard"|"medium"|"soft",
//                "reward": bool, "level_flippable": bool, "name": str,
//                "label": str, "default_weight": w0,
//                "default_level": "hard"|"medium"|"soft"
//                [, "units": [...]] [, "medium_fold": {...}]}}.
//
// key    the Python name; the k-th instance (k >= 2) of a name the objective
//        holds more than once is "<name>#<k>" (instance_keys, names.hpp), so
//        repeated picks (and repeated parametrized rules) do not overwrite
//        each other. "name" is always the plain Python name, "label" the
//        instance's display text (ConstraintMetadata::label; "" = none).
// costs  one raw cost per unit (every unit of the domain, in unit order), or
//        the single total of a global constraint.
// units  only on a SCOPED unit constraint (scoped_units(), e.g. a rule for a
//        few workers): the unit indices it evaluates, ascending. The other
//        cells of "costs" are 0 and never evaluated, which matters for the
//        literal offset formula (clip=False): it charges every evaluated
//        unit, a raw 0 included, and no other. Absent = every unit.
// medium_fold  {"kind": "into_soft" | "below_hard", "unit": u}: the DOMAIN's
//        MediumFold, on EVERY entry of a domain that has one (whatever level
//        the entry is on), because the fold applies to the whole score: a
//        below_hard domain reports hard * unit + medium even when the
//        selection holds no medium constraint at all. Absent on a domain
//        without a medium level.
// weight / level / exponent / offset / clip  the objective's CURRENT
//        metadata, which is the picks' when the domain's constraint_costs()
//        takes a selection.
// default_weight / default_level  what weight=None / level=None mean for the
//        component (ConstraintMetadata::default_weight / default_level): the
//        Python score() reads these, so re-pricing costs computed under one
//        selection with another leaves an unset knob at the real default.
template <typename Solution>
py::dict constraint_costs(DecomposedObjective<Solution>& objective, Solution& solution) {
    objective.rebuild(solution);
    objective.score();  // primes the per-unit cache
    constexpr MediumFold fold = DecomposedObjective<Solution>::kMediumFold;
    const auto entries = objective.constraint_costs();
    std::vector<std::string> names;
    names.reserve(entries.size());
    for (const auto& entry : entries) names.push_back(python_name(entry.name));
    const std::vector<std::string> keys = instance_keys(names);
    py::dict out;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        py::dict info;
        info["costs"] = py::cast(entry.unit_costs);
        info["weight"] = entry.weight;
        info["exponent"] = entry.exponent;
        info["offset"] = entry.offset;
        info["clip"] = entry.clip;
        info["global"] = entry.is_global;
        info["level"] = level_name(entry.level);
        info["reward"] = entry.reward;
        info["level_flippable"] = entry.level_flippable;
        info["name"] = names[i];
        info["label"] = entry.label;
        info["default_weight"] = entry.default_weight;
        info["default_level"] = level_name(entry.default_level);
        if (entry.scoped) info["units"] = py::cast(entry.units);
        // The sign rule's input (SignedCostLevelError): only where it holds,
        // so every other entry stays as it was.
        if (entry.signed_cost) info["signed"] = true;
        if (fold.has_medium()) {
            py::dict medium;
            medium["kind"] = fold.kind == MediumFold::Kind::BelowHard ? "below_hard" : "into_soft";
            medium["unit"] = fold.unit;
            info["medium_fold"] = medium;
        }
        out[py::str(keys[i])] = info;
    }
    return out;
}

// ---------------------------------------------------------------------------
// The five knobs of one pick, read the way the Python base reads them
// ---------------------------------------------------------------------------
// The picks are duck-typed, so the C++ side checks the types itself, with the
// same rules and the same wording as `_constraint.py` (_check_knobs /
// _level): what one path refuses, the other refuses too. The duck-typing
// rule, in the same words as the Python score_costs docstring:
//   A pick must carry `name`, `weight`, `level` and `exponent`. `offset` and
//   `clip` are optional and default to 0.0 and True. They only add shaping,
//   and their defaults change nothing. A missing weight, level or exponent
//   stays an AttributeError, because it is more likely a mistake, e.g. an
//   object still carrying `hard`.
//   weight    None, or a real number (numbers.Real, but not bool), finite
//             and >= 0. TypeError / ValueError.
//   level     None, or a string spelling a level ("hard", "medium", "soft"),
//             which a Python Level is. TypeError / ValueError.
//   exponent  None (= 1.0, no shaping: a duck-typed pick may leave it unset),
//             or a real number (not bool), finite and > 0.
//   offset    absent or None (= 0.0, no shift), or a real number (not bool),
//             finite, any sign.
//   clip      absent or None (= True, the threshold), or True / False.
// A numeric knob counts as the double float() makes of it (py::float_), which
// is also what the checks above see: an offset of Fraction(1, 10**400) is 0.0
// (no shift). _check_knobs checks and returns the same doubles.
// The result is a Knobs (level_guard.hpp), which restate_knobs applies.

namespace detail {

inline std::string quoted(const std::string& shown) {
    return py::repr(py::str(shown)).cast<std::string>();
}

inline std::string repr_of(const py::handle& value) { return py::repr(value).cast<std::string>(); }

// numbers.Real minus bool: what _check_knobs accepts as a weight/exponent.
// numbers.Real is looked up once per module (gil_safe_call_once_and_store,
// which also keeps it alive until the interpreter is gone), not per knob.
inline bool is_real_number(const py::handle& value) {
    if (py::isinstance<py::bool_>(value)) return false;
    PYBIND11_CONSTINIT static py::gil_safe_call_once_and_store<py::object> numbers_real;
    const py::object& real = numbers_real
                                     .call_once_and_store_result([] {
                                         return py::module_::import("numbers").attr("Real");
                                     })
                                     .get_stored();
    return py::isinstance(value, real);
}

// bool or numpy.bool_ (the only bool-like values clip accepts).
inline bool is_bool(const py::handle& value) {
    if (py::isinstance<py::bool_>(value)) return true;
    const py::handle type = py::type::handle_of(value);
    const std::string module = py::str(type.attr("__module__")).cast<std::string>();
    const std::string qualname = py::str(type.attr("__qualname__")).cast<std::string>();
    return module == "numpy" && (qualname == "bool_" || qualname == "bool");
}

}  // namespace detail

// Reads and checks one pick's knobs; `shown` is the Python name used in the
// messages.
inline Knobs read_knobs(const py::handle& item, const std::string& shown) {
    Knobs knobs;
    const std::string label = "constraint " + detail::quoted(shown);
    const py::object weight = item.attr("weight");
    if (!weight.is_none()) {
        if (!detail::is_real_number(weight)) {
            throw py::type_error(label + ": weight must be a number or None, not " +
                                 detail::repr_of(weight));
        }
        const double value = py::float_(weight).cast<double>();
        if (!std::isfinite(value) || value < 0.0) {
            throw py::value_error(label + ": weight must be finite and >= 0, not " +
                                  detail::repr_of(weight));
        }
        knobs.weight = value;
    }
    const py::object level = item.attr("level");
    if (!level.is_none()) {
        if (!py::isinstance<py::str>(level)) {
            throw py::type_error(label + ": level must be a Level, its name or None, not " +
                                 detail::repr_of(level));
        }
        knobs.level = level_named(level.cast<std::string>());
        if (!knobs.level) {
            throw py::value_error(label + ": level must be 'hard', 'medium' or 'soft', not " +
                                  detail::repr_of(level));
        }
    }
    const py::object exponent = item.attr("exponent");
    if (!exponent.is_none()) {
        if (!detail::is_real_number(exponent)) {
            throw py::type_error(label + ": exponent must be a number, not " +
                                 detail::repr_of(exponent));
        }
        const double value = py::float_(exponent).cast<double>();
        if (!std::isfinite(value) || value <= 0.0) {
            throw py::value_error(label + ": exponent must be finite and > 0, not " +
                                  detail::repr_of(exponent));
        }
        knobs.exponent = value;
    }
    const py::object offset = py::getattr(item, "offset", py::none());
    if (!offset.is_none()) {
        if (!detail::is_real_number(offset)) {
            throw py::type_error(label + ": offset must be a number, not " +
                                 detail::repr_of(offset));
        }
        const double value = py::float_(offset).cast<double>();
        if (!std::isfinite(value)) {
            throw py::value_error(label + ": offset must be finite, not " +
                                  detail::repr_of(offset));
        }
        knobs.offset = value;
    }
    const py::object clip = py::getattr(item, "clip", py::none());
    if (!clip.is_none()) {
        if (!detail::is_bool(clip)) {
            throw py::type_error(label + ": clip must be True or False, not " +
                                 detail::repr_of(clip));
        }
        knobs.clip = PyObject_IsTrue(clip.ptr()) == 1;
    }
    return knobs;
}

// Re-states one pick's knobs on a component a domain factory built (with
// its kDefaultWeight / kDefaultLevel, so None keeps them): the same checks
// and the same rule (restate_knobs, level_guard.hpp; the exponent is always
// applied) as apply_constraints, for code that cannot go through an assembly
// (employee-scheduling's constraint factory, which may add a constraint several times).
// Apply it to the OUTERMOST component — after wrapping in a ScopedUnit, which
// copies the inner component's metadata.
//
//   auto unit = std::make_unique<MaxConsecutiveDaysCost>(
//           MaxConsecutiveDaysCost::kDefaultWeight, value);
//   python::apply_knobs(*unit, pick, "max_consecutive_days_cost", MediumFold::none());
inline void apply_knobs(ConstraintMetadata& constraint, const py::handle& item,
                        const std::string& shown, MediumFold fold) {
    const Knobs knobs = read_knobs(item, shown);
    try {
        restate_knobs(constraint, knobs, fold, detail::quoted(shown));
    } catch (const std::invalid_argument& error) {
        throw py::value_error(error.what());
    }
}

// ---------------------------------------------------------------------------
// The disruption constraint (score/constraint/disruption_cost.hpp), built from its pick
// ---------------------------------------------------------------------------
// `disruption_cost` is the one constraint every use case can score that no
// default assembly holds: it needs a reference plan, which the pick carries
// (the Python DisruptionCost spec's `reference`). apply_constraints builds it
// from every pick of that name, after the assembly's own picks, and a domain
// factory that builds its components itself (employee scheduling) calls
// disruption_of(). The reference is either
//   - the compiled problem of the use case (its Solution type), holding the
//     reference plan on the same entities and elements as the problem solved
//     (the packages make one with with_initial_solution(problem, plan)), or
//   - plain values: one value per entity (-1 = none) on the assignment shape,
//     the element ids of every list on the sequence shape. Entities or
//     elements past the end of them have no reference (new ones).
// `predecessor_weight` (sequence shape; absent or None = 0) prices a changed
// predecessor. The knobs are read and checked as for every pick.

inline constexpr const char* kDisruptionName = "disruption_cost";

// The catalog row of the disruption constraint: what bind_info_rows appends
// to every use case's constraint_info() (default_enabled false: it is scored
// only when picked, with a reference).
inline ConstraintInfo disruption_info() {
    return {DisruptionCostDefaults::kName,
            DisruptionCostDefaults::kDefaultLevel,
            DisruptionCostDefaults::kDefaultWeight,
            /*level_flippable=*/true,
            /*reward=*/false,
            /*is_global=*/false,
            /*default_enabled=*/false};
}

// Whether `reference` can be read only once: an iterator, or a list with one inside.
inline bool read_only_once(const py::handle& reference) {
    if (PyIter_Check(reference.ptr())) return true;
    if (!py::isinstance<py::list>(reference) && !py::isinstance<py::tuple>(reference)) return false;
    for (const py::handle part : reference) {
        if (PyIter_Check(part.ptr())) return true;
    }
    return false;
}

template <typename Solution>
DisruptionReference disruption_reference(const py::handle& reference) {
    if (reference.is_none()) {
        throw py::value_error(
                "constraint 'disruption_cost' needs a reference plan: "
                "DisruptionCost(reference=<the earlier plan>)");
    }
    if (py::isinstance<Solution>(reference)) {
        return DisruptionReference::of(reference.cast<const Solution&>());
    }
    try {
        // Every start of a solve reads the reference. DisruptionCost reads an iterator into a
        // list; another object with its fields would give the first start alone a reference.
        if (read_only_once(reference)) throw py::cast_error();
        if constexpr (SolutionTraits<Solution>::shape == Shape::Assignment) {
            return DisruptionReference::of_values(reference.cast<std::vector<int>>());
        } else {
            return DisruptionReference::of_lists(reference.cast<std::vector<std::vector<int>>>());
        }
    } catch (const py::cast_error&) {
        const std::string type =
                py::str(py::type::handle_of<Solution>().attr("__name__")).cast<std::string>();
        throw py::type_error(
                "constraint 'disruption_cost': reference must be a " + type +
                " of the same problem holding the earlier plan (a model's solve() makes one "
                "from a solved model or its dict), or its plain " +
                (SolutionTraits<Solution>::shape == Shape::Assignment
                         ? std::string("values (one per entity, -1 = none)")
                         : std::string("lists (the element ids of every list)")) +
                ", not " + detail::repr_of(py::type::handle_of(reference)));
    } catch (const std::invalid_argument& error) {
        throw py::value_error(error.what());
    }
}

// The disruption constraint of one pick, its knobs applied: the reference
// and the predecessor weight given apart (a factory that reads its domain
// parameters from a dict), or read off the pick (the overload below).
template <typename Solution>
std::unique_ptr<UnitConstraint<Solution>> disruption_of(const py::handle& pick,
                                                        const py::handle& reference_given,
                                                        const py::handle& given) {
    const std::string shown = kDisruptionName;
    const Knobs knobs = read_knobs(pick, shown);
    double predecessor_weight = 0.0;
    if (!given.is_none()) {
        if (!detail::is_real_number(given)) {
            throw py::type_error(
                    "constraint 'disruption_cost': predecessor_weight must be a number, not " +
                    detail::repr_of(given));
        }
        predecessor_weight = py::reinterpret_borrow<py::object>(given).cast<double>();
    }
    DisruptionReference reference = disruption_reference<Solution>(reference_given);
    try {
        auto constraint = std::make_unique<DisruptionCost<Solution>>(std::move(reference),
                                                                     predecessor_weight);
        restate_knobs(*constraint, knobs, MediumFoldOf<Solution>::value, detail::quoted(shown));
        return constraint;
    } catch (const std::invalid_argument& error) {
        throw py::value_error(error.what());
    }
}

template <typename Solution>
std::unique_ptr<UnitConstraint<Solution>> disruption_of(const py::handle& pick) {
    return disruption_of<Solution>(pick, py::getattr(pick, "reference", py::none()),
                                   py::getattr(pick, "predecessor_weight", py::none()));
}

// Applies the constraint picks coming from Python (<pkg>.constraints) to a
// domain's default assembly: the name of a component plus the metadata to
// re-state on it. Duck-typed on purpose — any object carrying
// name/weight/level/exponent (and optionally offset/clip) works, which is what
// lets the spec dataclasses stay plain Python. The five knobs:
//   weight    None = the component's kDefaultWeight (in units of its level),
//             else a finite number >= 0
//   level     None = the component's kDefaultLevel, otherwise "hard",
//             "medium" or "soft" (a Python Level). See checked_level for what
//             a domain or a constraint refuses.
//   exponent  1.0 = no shaping, else finite and > 0; always applied, so an
//             explicit 1.0 (or None) resets a default assembly component
//             built with another exponent, as the Python score() reads it
//   offset    0.0 = no shift, else finite (any sign); always applied
//   clip      True = the threshold, False = the literal formula (shape_cost);
//             always applied. The hard-0 rule: check_literal_offset.
// (read_knobs above). A wrong type is a TypeError, every other refusal a
// ValueError, each naming the constraint by its Python name, in the words
// of the Python base.
//
// The picks REPLACE the default set: passing three of them scores exactly
// those three. Passing None keeps every default; an empty list is an error,
// not "the defaults" (a filter that came back empty is a mistake, and the
// Python get_constraints() rejects it for the same reason). Since the
// assembly already looks components up by name, there is no name -> factory
// registry here to drift out of sync.
//
// A name may be picked several times. Every pick is its own instance with
// its own knobs, scored independently; the instances add up (identical
// picks simply count twice). The first pick of a name re-states the default
// component; each further pick is a fresh copy of it, taken from a new
// default assembly (so the same domain parameters as the default instance),
// with that pick's knobs, appended after it as a repeat (ConstraintAssembly::
// add_repeats), so the objective computes the raw cost of a unit constraint
// once for all its picks. constraint_costs() keys the k-th instance "<name>#<k>"
// (instance_keys), the order Python's instance_keys derives from the list.
//
//   opy::apply_constraints([] { return defaultConstraints(); }, constraints)
//   opy::apply_constraints([&] { return defaultConstraints(problem); }, constraints)
//
// `defaults` is a callable returning the domain's default assembly; it is
// called once, plus once per repeated pick. That assembly must hold every
// name ONCE: the knobs are re-stated by name (restate_knobs), which
// ConstraintAssembly refuses for a name held several times. Repeats only
// ever join through add_repeats() below, after every by-name edit. Every
// call must build the same components (the same types with the same domain
// parameters): that is what makes a copy a repeat whose raw cost is the
// first instance's. A pick's domain parameters (params()) are not read here: a domain whose
// constraints take parameters builds each pick's component itself and re-states its knobs with
// apply_knobs (employee-scheduling's constraint factory).
template <typename Factory, typename = std::enable_if_t<std::is_invocable_v<Factory&>>>
std::decay_t<std::invoke_result_t<Factory&>> apply_constraints(Factory&& defaults,
                                                               const py::object& constraints) {
    using Assembly = std::decay_t<std::invoke_result_t<Factory&>>;
    using Solution = typename Assembly::solution_type;
    Assembly assembly = defaults();
    if (constraints.is_none()) return assembly;
    std::vector<std::string> picked;  // each name once, in first-pick order
    std::vector<Assembly> copies;     // one single-component assembly per repeat
    std::vector<Assembly> extended;   // one single-component assembly per extension pick
    std::vector<std::unique_ptr<UnitConstraint<Solution>>> disruptions;  // in pick order
    for (py::handle item : constraints) {
        const std::string wanted = item.attr("name").template cast<std::string>();
        if (wanted == kDisruptionName) {
            disruptions.push_back(disruption_of<Solution>(item));
            continue;
        }
        const bool scored = scores_name(assembly, wanted);
        if (!scored) {
            Assembly extension;
            if (ConstraintExtension<Assembly>::add(extension, item)) {
                const std::vector<std::string> built = extension.names();
                if (built.size() != 1 || python_name(built.front()) != wanted) {
                    throw std::logic_error("the constraint extension built " +
                                           std::to_string(built.size()) + " components for '" +
                                           wanted + "'");
                }
                try {
                    restate_knobs(extension, built.front(), read_knobs(item, wanted),
                                  detail::quoted(wanted));
                } catch (const std::invalid_argument& error) {
                    throw py::value_error(error.what());
                }
                extended.push_back(std::move(extension));
                continue;
            }
        }
        refuse_unscored(item, scored);
        const std::string name = resolve_name(assembly, wanted);
        const std::string shown = python_name(name);
        const Knobs knobs = read_knobs(item, shown);
        const bool repeat = std::find(picked.begin(), picked.end(), name) != picked.end();
        try {
            if (!repeat) {
                restate_knobs(assembly, name, knobs, detail::quoted(shown));
            } else {
                Assembly copy = defaults();
                restate_knobs(copy, name, knobs, detail::quoted(shown));
                copy.only(std::vector<std::string>{name});
                copies.push_back(std::move(copy));
            }
        } catch (const std::invalid_argument& error) {
            throw py::value_error(error.what());
        }
        if (!repeat) picked.push_back(name);
    }
    if (picked.empty() && extended.empty() && disruptions.empty()) {
        throw py::value_error("constraints must not be empty (pass None for the defaults)");
    }
    assembly.only(picked);
    for (Assembly& copy : copies) assembly.add_repeats(std::move(copy));
    for (Assembly& extension : extended) assembly.add_instances(std::move(extension));
    // Each disruption pick is its own instance (its own reference), after the picks' units.
    for (auto& disruption : disruptions) assembly.add_instance(std::move(disruption));
    return assembly;
}

// The picks as a list: every start reads them, and a generator can be read only once. None stays
// None, the use case's defaults.
inline py::object picks_of(const py::object& constraints) {
    return constraints.is_none() ? constraints : py::object(py::list(constraints));
}

// One calculator per start, as a calculator is stateful and starts cannot share one: what
// `make_calculator(picks)` returns, `starts` times. It reads Python picks, so call this with the
// GIL held and before any start runs.
template <typename MakeCalculator>
auto calculators_for(int starts, const py::object& constraints,
                     const MakeCalculator& make_calculator) {
    const py::object picks = picks_of(constraints);
    std::vector<decltype(make_calculator(picks))> calculators;
    calculators.reserve(static_cast<std::size_t>(std::max(1, starts)));
    for (int start = 0; start < std::max(1, starts); ++start) {
        calculators.push_back(make_calculator(picks));
    }
    return calculators;
}

// A calculator on `picks`; `defaults` is the use case's default assembly (apply_constraints).
template <typename Problem, typename Factory>
std::unique_ptr<DecomposedObjective<Problem>> calculator_on(const Factory& defaults,
                                                            const py::object& picks) {
    auto calculator = std::make_unique<DecomposedObjective<Problem>>();
    apply_constraints(defaults, picks).into(*calculator);
    return calculator;
}

// Solves `problem` in place on independent starts, start i scored by calculators[i]
// (calculators_for: Config::parallel_solver_count of them). Every start is the use case's
// solve(problem, calculator) on a Solver(config) of its own, so one start is exactly that solve.
// The rest is solve_parallel_starts' contract (solver_config.hpp), the one of a solve without
// picks.
template <typename Solver, typename Problem, typename Calculators>
void solve_starts(const Solver& solver, Problem& problem, const Calculators& calculators) {
    py::gil_scoped_release release;
    solve_parallel_starts(solver.config(), problem,
                          [&calculators](const auto& config, Problem& candidate, int start) {
                              Solver(config).solve(candidate,
                                                   *calculators[static_cast<std::size_t>(start)]);
                          });
}

// The body of Solver.solve_with_constraints: solve_starts on the caller's picks.
//
//   opy::solve_with_constraints(solver, problem, [] { return defaultConstraints(); }, constraints);
template <typename Solver, typename Problem, typename Factory>
void solve_with_constraints(const Solver& solver, Problem& problem, const Factory& defaults,
                            const py::object& constraints) {
    solve_starts(solver, problem,
                 calculators_for(solver.config().parallel_solver_count, constraints,
                                 [&defaults](const py::object& picks) {
                                     return calculator_on<Problem>(defaults, picks);
                                 }));
}

// Rule 1 of "The range of a score" (level.hpp) in Python's words: the
// constraint's Python name and Python's repr() of the contribution, so a
// solve and score(constraint_costs(...), picks) refuse the same pick with
// the same OverflowError text. The sign rule (SignedCostLevelError, thrown at
// reset) likewise becomes the mirror's ValueError. Module-local: each
// package's extension translates the exceptions its own copy of the engine
// throws.
inline void register_contribution_overflow_translator() {
    py::register_local_exception_translator([](std::exception_ptr pending) {
        try {
            if (pending) std::rethrow_exception(pending);
        } catch (const ContributionOverflowError& error) {
            const std::string shown = py::repr(py::float_(error.value())).cast<std::string>();
            const std::string text = ContributionOverflowError::message(
                    python_name(error.constraint()), shown, error.beyond_hard_limit());
            PyErr_SetString(PyExc_OverflowError, text.c_str());
        } catch (const SignedCostLevelError& error) {
            const std::string text =
                    SignedCostLevelError::message(python_name(error.constraint()), error.level());
            PyErr_SetString(PyExc_ValueError, text.c_str());
        }
    });
}

// Binds `<pkg>._core.constraint_info()` and its row type
// `<pkg>._core.ConstraintInfo`:
//
//   ConstraintInfo(name='facility_capacity_cost', default_level='hard',
//                  default_weight=1.0, level_flippable=True, reward=False,
//                  default_enabled=True)
//
//   bind_constraint_info(m, default_assembly)
//       one row per constraint of the DEFAULT assembly, in list_constraints()
//       order; default_enabled = default_weight > 0.
//   bind_constraint_info(m, default_assembly, catalog_assembly)
//       for a domain that builds more constraints than it scores by default
//       (employee-scheduling): catalog_info() — the default rows, then one row
//       per catalog-only constraint with default_enabled=False. Every name
//       the domain's factory accepts must be in one of the two assemblies, so
//       the server catalog and the CP-SAT plugins (cpsat-common reads these
//       rows) find each of them.
//
// Each argument is a callable returning a ConstraintAssembly (a lambda, so a
// domain whose factory takes arguments passes a neutral problem). The rows
// are a collections.namedtuple created here and registered on the module, so
// they are plain values: attribute access, ==, repr, _asdict() and pickling
// (by reference to <pkg>._core.ConstraintInfo) all work without a pybind11
// class, which also keeps them identical in a standalone package and in the
// optimaru wheel.
namespace detail {

// The worker the test seam fails, -1 = none (module-local, like the hook).
inline int& failing_worker_thread() {
    static int index = -1;
    return index;
}

inline void fail_worker_thread_start(int index) {
    if (index == failing_worker_thread()) {
        throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again),
                                "injected worker thread creation failure");
    }
}

// `<pkg>._core._fail_worker_thread_start(index)`: a private test seam over
// optimaru::worker_thread_start_hook (optimaru/utils/worker_threads.hpp). From the
// next parallel solve on, creating worker thread `index` of every pool in this
// module fails with std::system_error ("injected worker thread creation
// failure", a RuntimeError in Python), as std::thread does when the system
// has no thread left; -1 switches it off again. The package tests use it to
// check that such a solve stops and joins the workers already running and
// raises instead of calling std::terminate. Not for production use.
inline void bind_worker_thread_seam(py::module_& m) {
    m.def(
            "_fail_worker_thread_start",
            [](int index) {
                failing_worker_thread() = index;
                worker_thread_start_hook = index < 0 ? nullptr : &fail_worker_thread_start;
            },
            py::arg("index"),
            "Test seam: fail the creation of worker thread `index` in every parallel "
            "solve from now on (-1 = off).");
}

template <typename Rows>
void bind_info_rows(py::module_& m, Rows rows_of) {
    register_contribution_overflow_translator();
    bind_worker_thread_seam(m);
    py::object namedtuple = py::module_::import("collections").attr("namedtuple");
    py::object row_type = namedtuple(
            "ConstraintInfo", py::make_tuple("name", "default_level", "default_weight",
                                             "level_flippable", "reward", "default_enabled"));
    row_type.attr("__module__") = m.attr("__name__");
    row_type.attr("__doc__") =
            "One catalog row: the constraint's Python name, its default level "
            "('hard' | 'medium' | 'soft'), its default weight (in units of that "
            "level), whether a pick's level may change it, whether it is a "
            "reward (raw cost <= 0; level='hard' is refused), and whether it is "
            "scored when no constraints are named (in the default set at a "
            "default weight > 0).";
    m.attr("ConstraintInfo") = row_type;
    m.def(
            "constraint_info",
            [row_type, rows_of]() {
                std::vector<ConstraintInfo> catalog = rows_of();
                // Every use case can score the disruption constraint (it is built from its pick,
                // not held by an assembly): its row comes last, unless a catalog holds it.
                if (std::none_of(catalog.begin(), catalog.end(), [](const ConstraintInfo& row) {
                        return row.name == DisruptionCostDefaults::kName;
                    })) {
                    catalog.push_back(disruption_info());
                }
                py::list rows;
                for (const ConstraintInfo& row : catalog) {
                    rows.append(row_type(python_name(row.name), level_name(row.default_level),
                                         row.default_weight, row.level_flippable, row.reward,
                                         row.default_enabled));
                }
                return rows;
            },
            "The constraint catalog: one ConstraintInfo(name, default_level, "
            "default_weight, level_flippable, reward, default_enabled) per "
            "constraint, the list_constraints() defaults first, read off the C++ "
            "components' kDefaultWeight / kDefaultLevel.");
}

}  // namespace detail

template <typename Factory>
void bind_constraint_info(py::module_& m, Factory default_assembly) {
    detail::bind_info_rows(m, [default_assembly]() { return default_assembly().info(); });
}

template <typename DefaultFactory, typename CatalogFactory>
void bind_constraint_info(py::module_& m, DefaultFactory default_assembly,
                          CatalogFactory catalog_assembly) {
    // catalog_info's std::logic_error (a default declared differently in the
    // two assemblies: a domain bug) reaches Python as RuntimeError.
    detail::bind_info_rows(m, [default_assembly, catalog_assembly]() {
        return catalog_info(default_assembly(), catalog_assembly());
    });
}

// Binds the three module functions a use case exposes about its default
// assembly:
//
//   constraint_costs(<argument>, constraints=None)
//       the raw per-unit costs (constraint_costs above) of the default
//       assembly on a solution, or of the picks: what
//       <pkg>.constraints.score() turns into a score. Scoring once is enough,
//       re-pricing an assembly is Python arithmetic on these. In a use case
//       with a medium level every entry carries its "medium_fold".
//   list_constraints()
//       constraint_names() of the default assembly: the keys of the above.
//   constraint_info()
//       bind_constraint_info().
//
// The docstrings are the same in every use case; what is particular to one
// (its units, its levels) is in its `_core.pyi`, which the API reference shows.
//
// `defaults` is a callable returning the default ConstraintAssembly<Solution>
// and `argument` the keyword Python passes the solution by. `prepare(solution)`
// runs before the costs are read, for a use case whose constraints read data
// the solution caches (its ScoreCalculator::prepare):
//
//   opy::bind_constraints<KnapsackProblem>(m, "problem", [] { return defaultConstraints(); },
//                                          &ScoreCalculator::prepare);
template <typename Solution, typename Factory, typename Prepare>
void bind_constraints(py::module_& m, const char* argument, Factory defaults, Prepare prepare) {
    m.def(
            "constraint_costs",
            [defaults, prepare](Solution& solution, const py::object& constraints) {
                prepare(solution);
                DecomposedObjective<Solution> objective;
                apply_constraints(defaults, constraints).into(objective);
                return constraint_costs(objective, solution);
            },
            py::arg(argument), py::arg("constraints") = py::none(),
            "Raw costs of every constraint (one per unit, or one total for a global "
            "constraint), before weight/exponent/offset/level.");
    m.def(
            "list_constraints", [defaults] { return constraint_names(defaults()); },
            "The constraint names of this use case, in default-assembly order.");
    bind_constraint_info(m, defaults);
}

template <typename Solution, typename Factory>
void bind_constraints(py::module_& m, const char* argument, Factory defaults) {
    bind_constraints<Solution>(m, argument, defaults, [](Solution&) {});
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_CONSTRAINT_BINDING_HPP
