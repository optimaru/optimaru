// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_PLACEMENT_BINDING_HPP
#define OPTIMARU_PYTHON_PLACEMENT_BINDING_HPP

// ---------------------------------------------------------------------------
// Python placement analysis binding
// ---------------------------------------------------------------------------
// `<pkg>._core.recommend_placements()` and `<pkg>._core.explain_placements()`,
// the pybind11 side of analysis/placement_analysis.hpp. Like constraint_costs()
// they score locally, on the objective of the default constraints or of the
// picks, and change nothing: the solution leaves as it came in.
//
//   opy::PlacementNames<Plan> names;
//   names.element = [](const Plan& p, int i) { return py::cast(p.visits[i].id); };
//   names.list = [](const Plan& p, int l) { return py::cast(p.vehicles[l].id); };
//   names.pool = [](const Plan& p) { return static_cast<int>(p.vehicles.size()); };
//   opy::bind_placement_analysis<Plan, Score>(m, "plan", build, names);
//   opy::bind_placement_analysis<Problem>(
//           m, "problem", opy::placement_objective<Problem>(defaults, &ScoreCalculator::prepare),
//           names);
//
// `build(solution, constraints)` returns the DecomposedObjective of the
// default constraints (constraints = None) or of the picks, exactly as the
// use case's constraint_costs() builds it, after any prepare step the use
// case needs; placement_objective(defaults, prepare) is that for a use case
// on bind_constraints(). `Reported` is the module's Score type:
// optimaru::Score or HardMediumSoftScore (decoded with the domain's medium
// fold); a use case with a Score of its own passes optimaru::Score and sets
// names.score_object and names.score_levels.
//
// The rows are keyed by the use case's ids (names.element / list / value),
// never by indices. Python's shape of them is in docs/use-cases/README.md
// ("Recommend and explain placements") and in every `_core.pyi`.

#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/analysis/placement_analysis.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/names.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"

namespace optimaru {
namespace python {

namespace py = pybind11;

// One placement unit of a sequence-shaped use case: the id Python names it
// by and its elements (one, or two kept in this order in one list).
struct PlacementUnit {
    py::object id;
    std::vector<int> elements;
};

template <typename Solution>
struct PlacementNames {
    // The id of element / entity i (sequence / assignment).
    std::function<py::object(const Solution&, int)> element;
    // Sequence: the id of list l.
    std::function<py::object(const Solution&, int)> list;
    // Assignment: the id of value v (v >= 0) of entity e.
    std::function<py::object(const Solution&, int, int)> value;
    // Sequence, optional: the unassigned list (-1 / unset = none). It is never
    // a candidate place; a placed unit's explain row moves it there.
    std::function<int(const Solution&)> pool;
    // Sequence, optional: the placement units. Unset = one per element, named
    // by `element`.
    std::function<std::vector<PlacementUnit>(const Solution&)> units;
    // Optional: why unit u (sequence) or entity e (assignment) is not
    // analysed on its own ("" = it is). recommend refuses it with ValueError;
    // explain lists it under "skipped". Assignment entities the traits pin are
    // skipped by explain whatever this says.
    std::function<std::string(const Solution&, int)> refuse;
    // Assignment, optional, plain C++ (they run without the GIL): the value
    // that stands for value v of entity e when several mean the same choice
    // (canonical_value), and whether v means "not placed" (unplaced_value:
    // explain lists the entity as unplaced and answers its best value that
    // places it). See ValueRules.
    std::function<int(const Solution&, int, int)> canonical_value;
    std::function<bool(const Solution&, int, int)> unplaced_value;
    // The word for what is placed, in messages ("visit", "shift").
    std::string noun = "element";
    // Non-empty: the use case does not answer these questions, and both
    // functions raise NotImplementedError with this text.
    std::string unsupported;
    // Optional: the Python object of an engine score, and its levels as
    // numbers (for "score_change"). Unset = from `Reported`.
    std::function<py::object(const Score&)> score_object;
    std::function<std::vector<double>(const Score&)> score_levels;
};

// The build of a use case on bind_constraints(): prepare(solution), then the
// default assembly or the picks (apply_constraints).
template <typename Solution, typename Factory, typename Prepare>
auto placement_objective(Factory defaults, Prepare prepare) {
    return [defaults, prepare](Solution& solution, const py::object& constraints) {
        prepare(solution);
        auto objective = std::make_unique<DecomposedObjective<Solution>>();
        apply_constraints(defaults, constraints).into(*objective);
        return objective;
    };
}

template <typename Solution, typename Factory>
auto placement_objective(Factory defaults) {
    return placement_objective<Solution>(defaults, [](Solution&) {});
}

namespace placement {

template <typename Solution, typename Reported>
py::object score_object(const PlacementNames<Solution>& names, const Score& score) {
    if (names.score_object) return names.score_object(score);
    if constexpr (std::is_same_v<Reported, HardMediumSoftScore>) {
        return py::cast(from_engine_score(MediumFoldOf<Solution>::value, score));
    } else {
        static_assert(std::is_same_v<Reported, Score>,
                      "set names.score_object for a Score other than Score / HardMediumSoftScore");
        return py::cast(score);
    }
}

template <typename Solution, typename Reported>
std::vector<double> score_levels(const PlacementNames<Solution>& names, const Score& score) {
    if (names.score_levels) return names.score_levels(score);
    if constexpr (std::is_same_v<Reported, HardMediumSoftScore>) {
        const HardMediumSoftScore s = from_engine_score(MediumFoldOf<Solution>::value, score);
        return {static_cast<double>(s.hard), static_cast<double>(s.medium),
                static_cast<double>(s.soft)};
    } else {
        return {static_cast<double>(score.hard), score.soft};
    }
}

inline py::object number(double value) {
    if (value == std::floor(value) && std::fabs(value) < 0x1p53) {
        return py::int_(static_cast<long long>(value));
    }
    return py::float_(value);
}

// The constraint keys of an objective's totals, as constraint_costs() keys
// them ("<name>#<k>" for the k-th instance of a name).
inline std::vector<std::string> keys_of(const std::vector<ConstraintTotal>& totals) {
    std::vector<std::string> names;
    names.reserve(totals.size());
    for (const auto& total : totals) names.push_back(python_name(total.name));
    return instance_keys(names);
}

struct Context {
    std::vector<std::string> keys;
    std::vector<ConstraintTotal> before;
};

inline py::list changes(const Context& context, const std::vector<ConstraintTotal>& after) {
    py::list out;
    for (const ConstraintChange& change : constraint_changes(context.before, after)) {
        const ConstraintTotal& total = context.before[change.index];
        py::dict row;
        row["name"] = context.keys[change.index];
        row["label"] = total.label;
        row["level"] = level_name(total.level);
        row["before"] = number(change.before);
        row["after"] = number(change.after);
        row["change"] = number(change.after - change.before);
        out.append(row);
    }
    return out;
}

// Names of the constraints a place makes worse: hard first, then medium,
// then soft; the largest worsening first within a level.
inline py::list blocked_by(const Context& context, const std::vector<ConstraintTotal>& after) {
    std::vector<ConstraintChange> worse;
    for (const ConstraintChange& change : constraint_changes(context.before, after)) {
        if (change.after > change.before) worse.push_back(change);
    }
    std::stable_sort(worse.begin(), worse.end(),
                     [&context](const ConstraintChange& a, const ConstraintChange& b) {
                         const Level la = context.before[a.index].level;
                         const Level lb = context.before[b.index].level;
                         if (la != lb) return la < lb;
                         return a.after - a.before > b.after - b.before;
                     });
    py::list out;
    for (const ConstraintChange& change : worse) out.append(context.keys[change.index]);
    return out;
}

template <typename Solution, typename Reported>
void fill_score(py::dict& row, const PlacementNames<Solution>& names, const Score& current,
                const Score& score) {
    row["score"] = score_object<Solution, Reported>(names, score);
    const std::vector<double> now = score_levels<Solution, Reported>(names, current);
    const std::vector<double> then = score_levels<Solution, Reported>(names, score);
    py::tuple delta(now.size());
    for (std::size_t i = 0; i < now.size(); ++i) delta[i] = number(then[i] - now[i]);
    row["score_change"] = delta;
}

template <typename Solution>
std::vector<PlacementUnit> units_of(const PlacementNames<Solution>& names,
                                    const Solution& solution) {
    if (names.units) return names.units(solution);
    std::vector<PlacementUnit> units;
    const int n = SolutionTraits<Solution>::element_count(solution);
    for (int e = 0; e < n; ++e) units.push_back({names.element(solution, e), {e}});
    return units;
}

[[noreturn]] inline void not_implemented(const std::string& text) {
    PyErr_SetString(PyExc_NotImplementedError, text.c_str());
    throw py::error_already_set();
}

inline std::string repr(const py::handle& value) { return py::repr(value).cast<std::string>(); }

template <typename Solution>
int pool_of(const PlacementNames<Solution>& names, const Solution& solution) {
    return names.pool ? names.pool(solution) : -1;
}

template <typename Solution>
py::list positions_of(const Solution& solution, const std::vector<int>& elements, int& list) {
    py::list positions;
    list = -1;
    for (int e : elements) {
        const placement_detail::Spot spot = placement_detail::locate(solution, e);
        if (spot.list < 0) continue;
        list = spot.list;
        positions.append(spot.position);
    }
    return positions;
}

// The engine's value rules for one solution, from the use case's names.
template <typename Solution>
ValueRules value_rules(const PlacementNames<Solution>& names, const Solution& solution) {
    ValueRules rules;
    if (names.canonical_value) {
        rules.canonical = [&names, &solution](int e, int v) {
            return names.canonical_value(solution, e, v);
        };
    }
    if (names.unplaced_value) {
        rules.unplaced = [&names, &solution](int e, int v) {
            return names.unplaced_value(solution, e, v);
        };
    }
    return rules;
}

}  // namespace placement

// Binds recommend_placements() and explain_placements() on the module.
template <typename Solution, typename Reported = Score, typename Build>
void bind_placement_analysis(py::module_& m, const char* argument, Build build,
                             PlacementNames<Solution> names) {
    using Traits = SolutionTraits<Solution>;
    // static: a lambda reads it without a capture (MSVC refuses an implicit capture in `if
    // constexpr`).
    static constexpr bool kSequence = Traits::shape == Shape::Sequence;

    m.def(
            "recommend_placements",
            [build, names](Solution& solution, const py::object& target, int top,
                           const py::object& constraints) {
                if (!names.unsupported.empty()) placement::not_implemented(names.unsupported);
                if (top < 1) throw py::value_error("top must be >= 1, not " + std::to_string(top));
                std::unique_ptr<DecomposedObjective<Solution>> built = build(solution, constraints);
                DecomposedObjective<Solution>& objective = *built;
                PlacementRecommendation result;
                int entity = -1;
                if constexpr (kSequence) {
                    const std::vector<PlacementUnit> units = placement::units_of(names, solution);
                    int found = -1;
                    for (std::size_t u = 0; u < units.size() && found < 0; ++u) {
                        if (units[u].id.equal(target)) found = static_cast<int>(u);
                    }
                    if (found < 0) {
                        throw py::value_error("no " + names.noun + " with id " +
                                              placement::repr(target));
                    }
                    if (names.refuse) {
                        const std::string why = names.refuse(solution, found);
                        if (!why.empty()) throw py::value_error(why);
                    }
                    const std::vector<int> elements =
                            units[static_cast<std::size_t>(found)].elements;
                    const int pool = placement::pool_of(names, solution);
                    py::gil_scoped_release release;
                    result = recommend_places(objective, solution, elements, top, pool);
                } else {
                    const int n = Traits::entity_count(solution);
                    int found = -1;
                    for (int e = 0; e < n && found < 0; ++e) {
                        if (names.element(solution, e).equal(target)) found = e;
                    }
                    if (found < 0) {
                        throw py::value_error("no " + names.noun + " with id " +
                                              placement::repr(target));
                    }
                    if (names.refuse) {
                        const std::string why = names.refuse(solution, found);
                        if (!why.empty()) throw py::value_error(why);
                    }
                    entity = found;
                    py::gil_scoped_release release;
                    result = recommend_values(objective, solution, found, top,
                                              placement::value_rules(names, solution));
                }
                const placement::Context context{placement::keys_of(result.current_totals),
                                                 result.current_totals};
                py::list rows;
                for (const PlacementOption& option : result.options) {
                    py::dict row;
                    if constexpr (kSequence) {
                        row["list"] = names.list(solution, option.list);
                        row["positions"] = py::cast(option.positions);
                    } else {
                        row["value"] = names.value(solution, entity, option.value);
                    }
                    placement::fill_score<Solution, Reported>(row, names, result.current,
                                                              option.score);
                    row["constraints"] = placement::changes(context, option.totals);
                    rows.append(row);
                }
                return rows;
            },
            py::arg(argument), py::arg("target"), py::arg("top") = 5,
            py::arg("constraints") = py::none(),
            "The best `top` places for one element or entity, best first, each with its score, "
            "the score change and the constraints whose weighted total changes. Read-only.");

    m.def(
            "explain_placements",
            [build, names](Solution& solution, const py::object& constraints) {
                if (!names.unsupported.empty()) placement::not_implemented(names.unsupported);
                std::unique_ptr<DecomposedObjective<Solution>> built = build(solution, constraints);
                DecomposedObjective<Solution>& objective = *built;
                py::list skipped;
                PlacementExplanation result;
                std::vector<py::object> ids;
                std::vector<std::vector<int>> units;  // sequence: the engine's units
                if constexpr (kSequence) {
                    const std::vector<PlacementUnit> all = placement::units_of(names, solution);
                    for (std::size_t u = 0; u < all.size(); ++u) {
                        const std::string why =
                                names.refuse ? names.refuse(solution, static_cast<int>(u)) : "";
                        if (!why.empty()) {
                            py::dict row;
                            row["id"] = all[u].id;
                            row["reason"] = why;
                            skipped.append(row);
                            continue;
                        }
                        units.push_back(all[u].elements);
                        ids.push_back(all[u].id);
                    }
                    const int pool = placement::pool_of(names, solution);
                    py::gil_scoped_release release;
                    result = explain_places(objective, solution, units, pool);
                } else {
                    const int n = Traits::entity_count(solution);
                    std::vector<int> entities;
                    for (int e = 0; e < n; ++e) {
                        ids.push_back(names.element(solution, e));
                        std::string why = entity_is_pinned<Traits>(solution, e) ? "pinned" : "";
                        if (why.empty() && names.refuse) why = names.refuse(solution, e);
                        if (!why.empty()) {
                            py::dict row;
                            row["id"] = ids.back();
                            row["reason"] = why;
                            skipped.append(row);
                            continue;
                        }
                        entities.push_back(e);
                    }
                    py::gil_scoped_release release;
                    result = explain_values(objective, solution, entities,
                                            placement::value_rules(names, solution));
                }
                const placement::Context context{placement::keys_of(result.current_totals),
                                                 result.current_totals};
                const auto id_of = [&ids](const ExplainedUnit& row) {
                    return ids[static_cast<std::size_t>(row.unit)];
                };
                const auto fill_change = [&](py::dict& out, const ExplainedUnit& row) {
                    if (!row.has_change) {
                        out["score"] = py::none();
                        out["score_change"] = py::none();
                        out["constraints"] = py::list();
                        return;
                    }
                    placement::fill_score<Solution, Reported>(out, names, result.current,
                                                              row.change.score);
                    out["constraints"] = placement::changes(context, row.change.totals);
                };
                py::list placed;
                for (const ExplainedUnit& row : result.placed) {
                    py::dict out;
                    out["id"] = id_of(row);
                    if constexpr (kSequence) {
                        int list = -1;
                        const py::list positions = placement::positions_of(
                                solution, units[static_cast<std::size_t>(row.unit)], list);
                        out["list"] = list >= 0 ? names.list(solution, list) : py::none();
                        out["positions"] = positions;
                    } else {
                        const int value = Traits::value_of(solution, row.unit);
                        out["value"] = names.value(solution, row.unit, value);
                        out["alternative"] =
                                row.has_change ? names.value(solution, row.unit, row.change.value)
                                               : py::none();
                    }
                    fill_change(out, row);
                    placed.append(out);
                }
                py::list unplaced;
                for (const ExplainedUnit& row : result.unplaced) {
                    py::dict out;
                    out["id"] = id_of(row);
                    if (row.has_change) {
                        py::dict best;
                        if constexpr (kSequence) {
                            best["list"] = names.list(solution, row.change.list);
                            best["positions"] = py::cast(row.change.positions);
                        } else {
                            best["value"] = names.value(solution, row.unit, row.change.value);
                        }
                        out["best"] = best;
                        out["blocked_by"] = placement::blocked_by(context, row.change.totals);
                    } else {
                        out["best"] = py::none();
                        out["blocked_by"] = py::list();
                    }
                    fill_change(out, row);
                    unplaced.append(out);
                }
                py::dict out;
                out["score"] = placement::score_object<Solution, Reported>(names, result.current);
                out["change"] = kSequence ? "unassign" : "reassign";
                out["placed"] = placed;
                out["unplaced"] = unplaced;
                out["skipped"] = skipped;
                return out;
            },
            py::arg(argument), py::arg("constraints") = py::none(),
            "Per placed element or entity, the score change of taking it out (sequence) or of "
            "moving it to its best other value (assignment), by constraint; per unplaced one, "
            "its best place and the constraints that get worse there. Read-only.");
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_PLACEMENT_BINDING_HPP
