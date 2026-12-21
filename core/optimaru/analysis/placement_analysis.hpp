// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_ANALYSIS_PLACEMENT_ANALYSIS_HPP
#define OPTIMARU_ANALYSIS_PLACEMENT_ANALYSIS_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/solution_traits.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// Placement analysis: recommend and explain, read-only
// ---------------------------------------------------------------------------
// Two questions asked of a solution (solved or partial) without solving it:
//
//   recommend  where could this element (sequence shape) or entity
//              (assignment shape) go? Every place, scored, the best N kept,
//              each with the weighted total of every constraint there.
//   explain    what does each placed element or entity cost? A placed one is
//              taken out (sequence: to the unassigned pool, or out of every
//              list where there is none) or moved to its best other value
//              (assignment), and the score and the totals there are kept. An
//              unplaced one gets its best place, the constraints that get
//              worse there being what keeps it out.
//
// Both edit the solution through an Editor on a DecomposedObjective and put
// every change back before they return, so the solution leaves as it came in:
// the same lists in the same order, the same values. Nothing here draws a
// random number, so the answer is a function of the solution alone; ties keep
// the scan order (list by list, position by position; value by value).
//
// The unit of a sequence-shape question is a "placement unit": one element,
// or two that go into one list with the first before the second (a pickup
// and its delivery). A use case whose elements only make sense together in
// other ways refuses the question in its bindings (see the Python binding,
// placement_binding.hpp).

// One candidate placement and what it scores.
struct PlacementOption {
    // Sequence shape: the list, and the position of each member of the unit
    // in it once placed (ascending). Both empty / -1 for "taken out".
    int list = -1;
    std::vector<int> positions;
    // Assignment shape: the value (-1 = none).
    int value = -1;
    Score score;
    // constraint_totals() with the unit placed here, in the objective's order.
    std::vector<ConstraintTotal> totals;
};

// recommend_*: the solution as it is, and the best places first.
struct PlacementRecommendation {
    Score current;
    std::vector<ConstraintTotal> current_totals;
    std::vector<PlacementOption> options;
};

// explain_*: one row per unit (sequence) or entity (assignment).
struct ExplainedUnit {
    int unit = -1;        // index into the units given (sequence) or the entity
    bool placed = false;  // in a list other than the pool / has a value
    // placed: the solution with the unit taken out (sequence) or moved to its
    // best other value (assignment). unplaced: its best place.
    // has_change = false when there is none (no list to go to, no other value).
    bool has_change = false;
    PlacementOption change;
};

struct PlacementExplanation {
    Score current;
    std::vector<ConstraintTotal> current_totals;
    std::vector<ExplainedUnit> placed;    // best change first
    std::vector<ExplainedUnit> unplaced;  // best place first
};

// Assignment shape, optional: which values the scans leave out, and which
// values mean "not placed" (a no-bed value, an unselected item). Both take
// (entity, value).
// - canonical: the value that stands for v when several values mean the
//   same choice for this entity (a decoder that folds value slots past the
//   entity's own options). Only canonical values are ranked, and explain's
//   "best other value" is never one that means the entity's current choice.
// - unplaced: an entity at such a value is listed as unplaced by explain,
//   and its row is its best value that is not one of these.
struct ValueRules {
    std::function<int(int, int)> canonical;
    std::function<bool(int, int)> unplaced;
};

namespace placement_detail {

struct Spot {
    int list = -1;
    int position = -1;
};

// Candidates in scan order; the best `top` first, ties kept in scan order.
struct Candidate {
    Score score;
    int list = -1;
    int first = -1;
    int second = -1;
    int value = -1;
    std::size_t order = 0;
};

inline void keep_best(std::vector<Candidate>& candidates, int top) {
    const auto better = [](const Candidate& a, const Candidate& b) {
        if (a.score > b.score) return true;
        if (b.score > a.score) return false;
        return a.order < b.order;
    };
    const std::size_t keep =
            std::min(candidates.size(), static_cast<std::size_t>(std::max(top, 0)));
    std::partial_sort(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(keep),
                      candidates.end(), better);
    candidates.resize(keep);
}

template <typename Solution>
Spot locate(const Solution& solution, int element) {
    using Traits = SolutionTraits<Solution>;
    const int lists = Traits::list_count(solution);
    for (int l = 0; l < lists; ++l) {
        const int size = Traits::list_size(solution, l);
        for (int p = 0; p < size; ++p) {
            if (Traits::element_at(solution, l, p) == element) return {l, p};
        }
    }
    return {};
}

template <typename Solution>
void check_unit(const Solution& solution, const std::vector<int>& unit) {
    using Traits = SolutionTraits<Solution>;
    if (unit.empty() || unit.size() > 2) {
        throw std::invalid_argument("a placement unit holds one element or two (got " +
                                    std::to_string(unit.size()) + ")");
    }
    const int n = Traits::element_count(solution);
    for (int e : unit) {
        if (e < 0 || e >= n) {
            throw std::out_of_range("element " + std::to_string(e) + " is not in [0, " +
                                    std::to_string(n) + ")");
        }
    }
    if (unit.size() == 2 && unit[0] == unit[1]) {
        throw std::invalid_argument("the two elements of a placement unit must differ");
    }
}

// Takes every member of `unit` out of its list; returns where each was, in
// removal order, for put_back().
template <typename Solution>
std::vector<Spot> take_out(Editor<Solution>& editor, const std::vector<int>& unit) {
    std::vector<Spot> spots;
    for (int e : unit) {
        const Spot spot = locate(editor.solution(), e);
        if (spot.list >= 0) editor.remove(spot.list, spot.position);
        spots.push_back(spot);
    }
    return spots;
}

template <typename Solution>
void put_back(Editor<Solution>& editor, const std::vector<int>& unit,
              const std::vector<Spot>& spots) {
    for (std::size_t i = unit.size(); i-- > 0;) {
        if (spots[i].list >= 0) editor.insert(spots[i].list, spots[i].position, unit[i]);
    }
}

// Scores a detached unit at every place of every list but the pool.
template <typename Solution>
std::vector<Candidate> scan_places(Editor<Solution>& editor, const std::vector<int>& unit,
                                   int pool) {
    using Traits = SolutionTraits<Solution>;
    Solution& solution = editor.solution();
    Objective<Solution>& objective = editor.objective();
    std::vector<Candidate> candidates;
    const int lists = Traits::list_count(solution);
    for (int l = 0; l < lists; ++l) {
        if (l == pool) continue;
        const int size = Traits::list_size(solution, l);
        for (int i = 0; i <= size; ++i) {
            if (unit.size() == 1) {
                Score score;
                if (!objective.preview_insert(l, i, unit[0], score)) {
                    editor.insert(l, i, unit[0]);
                    score = editor.score();
                    editor.remove(l, i);
                }
                candidates.push_back({score, l, i, -1, -1, candidates.size()});
                continue;
            }
            editor.insert(l, i, unit[0]);
            for (int j = i + 1; j <= size + 1; ++j) {
                editor.insert(l, j, unit[1]);
                candidates.push_back({editor.score(), l, i, j, -1, candidates.size()});
                editor.remove(l, j);
            }
            editor.remove(l, i);
        }
    }
    return candidates;
}

// The option of a candidate, with the totals there (placed, read, undone).
template <typename Solution>
PlacementOption option_at(Editor<Solution>& editor, DecomposedObjective<Solution>& objective,
                          const std::vector<int>& unit, const Candidate& candidate) {
    PlacementOption option;
    option.list = candidate.list;
    option.positions.push_back(candidate.first);
    editor.insert(candidate.list, candidate.first, unit[0]);
    if (unit.size() == 2) {
        option.positions.push_back(candidate.second);
        editor.insert(candidate.list, candidate.second, unit[1]);
    }
    option.score = editor.score();
    option.totals = objective.constraint_totals();
    if (unit.size() == 2) editor.remove(candidate.list, candidate.second);
    editor.remove(candidate.list, candidate.first);
    return option;
}

template <typename Solution>
std::vector<PlacementOption> best_places(Editor<Solution>& editor,
                                         DecomposedObjective<Solution>& objective,
                                         const std::vector<int>& unit, int top, int pool) {
    std::vector<Candidate> candidates = scan_places(editor, unit, pool);
    keep_best(candidates, top);
    std::vector<PlacementOption> options;
    options.reserve(candidates.size());
    for (const Candidate& candidate : candidates) {
        options.push_back(option_at(editor, objective, unit, candidate));
    }
    return options;
}

template <typename Solution>
std::vector<Candidate> scan_values(Editor<Solution>& editor, int entity, int skip,
                                   const ValueRules& rules) {
    using Traits = SolutionTraits<Solution>;
    std::vector<Candidate> candidates;
    const int values = Traits::value_count(editor.solution());
    for (int v = 0; v < values; ++v) {
        if (rules.canonical) {
            const int c = rules.canonical(entity, v);
            if (c != v) continue;
            if (skip >= 0 && c == rules.canonical(entity, skip)) continue;
        } else if (v == skip) {
            continue;
        }
        editor.assign(entity, v);
        candidates.push_back({editor.score(), -1, -1, -1, v, candidates.size()});
    }
    return candidates;
}

template <typename Solution>
PlacementOption value_option(Editor<Solution>& editor, DecomposedObjective<Solution>& objective,
                             int entity, int value) {
    PlacementOption option;
    option.value = value;
    editor.assign(entity, value);
    option.score = editor.score();
    option.totals = objective.constraint_totals();
    return option;
}

template <typename Solution>
void check_entity(const Solution& solution, int entity) {
    using Traits = SolutionTraits<Solution>;
    const int n = Traits::entity_count(solution);
    if (entity < 0 || entity >= n) {
        throw std::out_of_range("entity " + std::to_string(entity) + " is not in [0, " +
                                std::to_string(n) + ")");
    }
}

// Ranks rows by the score of their change (best first), keeping the given
// order on ties; rows without a change go last.
inline void rank(std::vector<ExplainedUnit>& rows) {
    std::stable_sort(rows.begin(), rows.end(), [](const ExplainedUnit& a, const ExplainedUnit& b) {
        if (a.has_change != b.has_change) return a.has_change;
        return a.has_change && a.change.score > b.change.score;
    });
}

}  // namespace placement_detail

// Sequence shape: the best `top` places of a placement unit (one element, or
// two kept in order in one list), over every position of every list but
// `pool` (the unassigned list, -1 = none). A unit that is placed is taken out
// first, so its own place is among the candidates (at a score change of 0).
template <typename Solution>
PlacementRecommendation recommend_places(DecomposedObjective<Solution>& objective,
                                         Solution& solution, const std::vector<int>& unit, int top,
                                         int pool = -1) {
    static_assert(SolutionTraits<Solution>::shape == Shape::Sequence,
                  "recommend_places is for sequence-shaped solutions");
    placement_detail::check_unit(solution, unit);
    Editor<Solution> editor(solution, objective);
    PlacementRecommendation out;
    out.current = editor.score();
    out.current_totals = objective.constraint_totals();
    const std::vector<placement_detail::Spot> spots = placement_detail::take_out(editor, unit);
    out.options = placement_detail::best_places(editor, objective, unit, top, pool);
    placement_detail::put_back(editor, unit, spots);
    return out;
}

// Assignment shape: the best `top` values of an entity (its current value
// among them, at a score change of 0). A pinned entity is answered too: the
// question is what each value would score, not what the search may do.
template <typename Solution>
PlacementRecommendation recommend_values(DecomposedObjective<Solution>& objective,
                                         Solution& solution, int entity, int top,
                                         const ValueRules& rules = {}) {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Assignment,
                  "recommend_values is for assignment-shaped solutions");
    placement_detail::check_entity(solution, entity);
    Editor<Solution> editor(solution, objective);
    PlacementRecommendation out;
    out.current = editor.score();
    out.current_totals = objective.constraint_totals();
    const int original = Traits::value_of(solution, entity);
    std::vector<placement_detail::Candidate> candidates =
            placement_detail::scan_values(editor, entity, -2, rules);
    placement_detail::keep_best(candidates, top);
    for (const auto& candidate : candidates) {
        out.options.push_back(
                placement_detail::value_option(editor, objective, entity, candidate.value));
    }
    editor.assign(entity, original);
    return out;
}

// Sequence shape: every unit's row. A unit with a member in a list other
// than `pool` is placed: its row is the solution with every member taken out
// (moved to the end of `pool`, or out of every list where there is none). A
// unit with no member placed gets its best place (has_change = false when
// there is no list to place it in).
template <typename Solution>
PlacementExplanation explain_places(DecomposedObjective<Solution>& objective, Solution& solution,
                                    const std::vector<std::vector<int>>& units, int pool = -1) {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Sequence,
                  "explain_places is for sequence-shaped solutions");
    for (const auto& unit : units) placement_detail::check_unit(solution, unit);
    Editor<Solution> editor(solution, objective);
    PlacementExplanation out;
    out.current = editor.score();
    out.current_totals = objective.constraint_totals();
    for (std::size_t u = 0; u < units.size(); ++u) {
        const std::vector<int>& unit = units[u];
        bool placed = false;
        for (int e : unit) {
            const placement_detail::Spot spot = placement_detail::locate(solution, e);
            placed = placed || (spot.list >= 0 && spot.list != pool);
        }
        ExplainedUnit row;
        row.unit = static_cast<int>(u);
        row.placed = placed;
        const std::vector<placement_detail::Spot> spots = placement_detail::take_out(editor, unit);
        if (placed) {
            if (pool >= 0) {
                for (int e : unit) editor.insert(pool, Traits::list_size(solution, pool), e);
            }
            row.has_change = true;
            row.change.score = editor.score();
            row.change.totals = objective.constraint_totals();
            if (pool >= 0) {
                for (std::size_t i = unit.size(); i-- > 0;) {
                    editor.remove(pool, Traits::list_size(solution, pool) - 1);
                }
            }
        } else {
            std::vector<PlacementOption> best =
                    placement_detail::best_places(editor, objective, unit, 1, pool);
            if (!best.empty()) {
                row.has_change = true;
                row.change = std::move(best.front());
            }
        }
        placement_detail::put_back(editor, unit, spots);
        (placed ? out.placed : out.unplaced).push_back(std::move(row));
    }
    placement_detail::rank(out.placed);
    placement_detail::rank(out.unplaced);
    return out;
}

// Assignment shape: the row of every entity in `entities`. One with a value
// is placed: its row is the entity at its best OTHER value (has_change =
// false when there is no other value). One without a value gets its best
// value.
template <typename Solution>
PlacementExplanation explain_values(DecomposedObjective<Solution>& objective, Solution& solution,
                                    const std::vector<int>& entities,
                                    const ValueRules& rules = {}) {
    using Traits = SolutionTraits<Solution>;
    static_assert(Traits::shape == Shape::Assignment,
                  "explain_values is for assignment-shaped solutions");
    for (int e : entities) placement_detail::check_entity(solution, e);
    Editor<Solution> editor(solution, objective);
    PlacementExplanation out;
    out.current = editor.score();
    out.current_totals = objective.constraint_totals();
    for (int e : entities) {
        const int original = Traits::value_of(solution, e);
        ExplainedUnit row;
        row.unit = e;
        row.placed = original >= 0 && !(rules.unplaced && rules.unplaced(e, original));
        std::vector<placement_detail::Candidate> candidates =
                placement_detail::scan_values(editor, e, original, rules);
        if (!row.placed && rules.unplaced) {
            // An unplaced entity's row is its best place: drop the values
            // that also mean "not placed".
            candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                            [&](const placement_detail::Candidate& c) {
                                                return rules.unplaced(e, c.value);
                                            }),
                             candidates.end());
        }
        placement_detail::keep_best(candidates, 1);
        if (!candidates.empty()) {
            row.has_change = true;
            row.change =
                    placement_detail::value_option(editor, objective, e, candidates.front().value);
        }
        editor.assign(e, original);
        (row.placed ? out.placed : out.unplaced).push_back(std::move(row));
    }
    placement_detail::rank(out.placed);
    placement_detail::rank(out.unplaced);
    return out;
}

// One constraint whose weighted total differs between two totals lists of
// the same objective (constraint_totals(), positive = penalizing).
struct ConstraintChange {
    std::size_t index = 0;  // position in the totals
    double before = 0.0;
    double after = 0.0;
};

// The constraints whose total moved by more than floating-point noise.
inline std::vector<ConstraintChange> constraint_changes(const std::vector<ConstraintTotal>& before,
                                                        const std::vector<ConstraintTotal>& after) {
    if (before.size() != after.size()) {
        throw std::logic_error("constraint_changes: totals of different objectives");
    }
    std::vector<ConstraintChange> out;
    for (std::size_t i = 0; i < before.size(); ++i) {
        const double scale = std::max(std::fabs(before[i].cost), std::fabs(after[i].cost));
        if (std::fabs(after[i].cost - before[i].cost) > std::max(1e-9, 1e-12 * scale)) {
            out.push_back({i, before[i].cost, after[i].cost});
        }
    }
    return out;
}

}  // namespace optimaru

#endif  // OPTIMARU_ANALYSIS_PLACEMENT_ANALYSIS_HPP
