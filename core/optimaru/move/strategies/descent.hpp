// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_DESCENT_HPP
#define OPTIMARU_MOVE_STRATEGIES_DESCENT_HPP

#include <algorithm>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/small/list_move.hpp"
#include "optimaru/move/small/movable_entity.hpp"
#include "optimaru/solution/preview_evaluation.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Descent: draws a nearby pair and applies the best improving move over it until there is none or
// the sweep cap is reached. On large instances a random draw rarely hits an improvement; an
// exhaustive search of a small neighbourhood finds it.
//
//  - sequence: two nearby lists and every relocation between them, both ways. The granular mode
//    adds swaps, 2-opt, 2-opt* and small CROSS-exchange moves.
//  - assignment: a nearby entity pair, every value of each and the swap of the two.
//
// One application costs about |l1| * |l2| evaluations on sequence and 2 * value_count on
// assignment, so set its weight by the size of the neighbourhood
// (StrategySettings::descent_weight).
//
// It reports only strictly improving results, but still goes through the acceptor. An element
// relocated twice appears twice in `entities`.
template <typename Solution>
class Descent final : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    // `entity_hint` (assignment only, may be empty): where to start, e.g. at a violation, instead
    // of a uniform draw. `unordered_list` (sequence, -1 = none): a list whose order carries no
    // score, such as an unassigned pool; moves within it are not scanned.
    Descent(ElementIndex<Solution>& index, const Neighborhoods& nearby, int max_sweeps,
            const std::function<int(std::mt19937_64&)>& entity_hint, bool advanced_list = false,
            int list_max_segment = 2, int list_candidate_routes = 4, int unordered_list = -1)
        : index_(index),
          nearby_(nearby),
          max_sweeps_(max_sweeps),
          entity_hint_(entity_hint),
          advanced_list_(advanced_list),
          list_max_segment_(std::max(1, list_max_segment)),
          list_candidate_routes_(std::max(1, list_candidate_routes)),
          unordered_list_(unordered_list) {}

    const char* name() const override { return "descent"; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        applied_.clear();
        assignments_.clear();
        if constexpr (Traits::shape == Shape::Assignment) {
            return apply_basic(ctx, rng, entities);
        } else {
            Editor<Solution>& editor = ctx.editor;
            Solution& solution = editor.solution();
            const int list_count = Traits::list_count(solution);
            const int element_count = Traits::element_count(solution);
            if (list_count < 2 || element_count < 2) return false;
            throttle_.reset(ctx.stop_requested);
            evaluations_ = 0;

            const int seed = random_index(rng, element_count);
            const int l1 = index_.list_of(seed);
            if (l1 < 0) return false;

            // The pair: the seed's list and one of the closest lists that holds a neighbour of the
            // seed.
            int l2 = -1;
            std::vector<int> route_candidates;
            if (advanced_list_ && nearby_.enabled()) {
                for (int nb : nearby_.of(seed)) {
                    const int list = index_.list_of(nb);
                    if (list < 0 || list == l1) continue;
                    if (std::find(route_candidates.begin(), route_candidates.end(), list) ==
                        route_candidates.end()) {
                        route_candidates.push_back(list);
                        if (static_cast<int>(route_candidates.size()) >= list_candidate_routes_)
                            break;
                    }
                }
            } else if (nearby_.enabled()) {
                for (int nb : nearby_.of(seed)) {
                    const int list = index_.list_of(nb);
                    if (list >= 0 && list != l1) {
                        route_candidates.push_back(list);
                        break;
                    }
                }
            }
            if (!route_candidates.empty()) {
                l2 = route_candidates[static_cast<std::size_t>(rng() % route_candidates.size())];
            }
            if (l2 < 0) {
                l2 = random_index(rng, list_count - 1);
                if (l2 >= l1) ++l2;
            }

            Score current = editor.score();
            for (int sweep = 0; sweep < max_sweeps_ && !throttle_.stopped(); ++sweep) {
                if (advanced_list_ ? !best_granular_move(editor, current, l1, l2)
                                   : !best_relocate_between(editor, current, l1, l2))
                    break;
                current = editor.score();
            }
            if (applied_.empty()) return false;  // pair already locally optimal

            entities.clear();
            entities.reserve(applied_.size() * 2);
            for (const ListMove& move : applied_) {
                if (move.element1 >= 0) entities.push_back(move.element1);
                if (move.element2 >= 0 && move.element2 != move.element1)
                    entities.push_back(move.element2);
            }
            return true;
        }
    }

    void undo_last(OperatorContext<Solution>& ctx) override {
        if constexpr (Traits::shape == Shape::Assignment) {
            // In reverse order, so that a swap is undone correctly too.
            ctx.editor.begin_batch();
            for (auto it = assignments_.rbegin(); it != assignments_.rend(); ++it) {
                ctx.editor.assign(it->entity, it->previous_value);
            }
            ctx.editor.end_batch();
            assignments_.clear();
        } else {
            // Reverse order, so each operation sees the list state it created.
            for (auto it = applied_.rbegin(); it != applied_.rend(); ++it) {
                Moves::undo(ctx.editor, index_, *it);
            }
            applied_.clear();
        }
    }

private:
    using Moves = ListMoves<Solution>;

    // assignment: one variable write, with what it overwrote.
    struct Assignment {
        int entity;
        int previous_value;
    };

    // --- assignment ---

    // Draws an entity and a nearby partner, then applies the best improving change or swap of the
    // two until none is left or the sweep cap is reached.
    bool apply_basic(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
                     std::vector<int>& entities) {
        if constexpr (Traits::shape != Shape::Assignment) {
            (void)ctx;
            (void)rng;
            (void)entities;
            return false;
        } else {
            Editor<Solution>& editor = ctx.editor;
            Solution& solution = editor.solution();
            const int entity_count = Traits::entity_count(solution);
            const int value_count = Traits::value_count(solution);
            if (entity_count < 1 || value_count < 2) return false;

            int e1 = entity_hint_ ? entity_hint_(rng) : -1;
            if (e1 < 0 || e1 >= entity_count) e1 = random_index(rng, entity_count);
            e1 = movable_entity(solution, e1, rng);
            // Every entity is pinned: movable_entity returns the one it was given.
            if (entity_is_pinned<Traits>(solution, e1)) return false;

            // A nearby entity when nearby selection is configured, else a uniform draw. -1 =
            // descend on e1 alone.
            int e2 = -1;
            if (entity_count >= 2) {
                if (nearby_.enabled() && !nearby_.of(e1).empty()) {
                    e2 = nearby_.of(e1)[rng() % nearby_.of(e1).size()];
                } else {
                    e2 = random_index(rng, entity_count);
                }
                if (e2 == e1 || e2 < 0 || e2 >= entity_count ||
                    entity_is_pinned<Traits>(solution, e2)) {
                    e2 = -1;
                }
            }

            Score current = editor.score();
            for (int sweep = 0; sweep < max_sweeps_; ++sweep) {
                if (!best_change_or_swap_between(editor, current, e1, e2, value_count)) break;
                current = editor.score();
            }
            if (assignments_.empty()) return false;  // pair already locally optimal

            entities.clear();
            entities.reserve(assignments_.size());
            for (const Assignment& a : assignments_) entities.push_back(a.entity);
            return true;
        }
    }

    // One pass: tries every value for e1, every value for e2 and their swap, and applies the best
    // strictly improving one. Returns whether anything was applied. e2 < 0 restricts it to e1.
    bool best_change_or_swap_between(Editor<Solution>& editor, const Score& current_score, int e1,
                                     int e2, int value_count) {
        Solution& solution = editor.solution();
        Score best = current_score;
        int best_entity = -1, best_value = -1;
        bool best_is_swap = false;

        const int old1 = Traits::value_of(solution, e1);
        const int old2 = e2 >= 0 ? Traits::value_of(solution, e2) : -1;

        for (int pick = 0; pick < (e2 >= 0 ? 2 : 1); ++pick) {
            const int e = pick == 0 ? e1 : e2;
            const int old = pick == 0 ? old1 : old2;
            for (int v = 0; v < value_count; ++v) {
                if (v == old) continue;
                const Score candidate = score_change(editor, e, v);
                if (candidate > best) {
                    best = candidate;
                    best_entity = e;
                    best_value = v;
                }
            }
            // Put it back, if a value was tried in place.
            if (Traits::value_of(solution, e) != old) editor.assign(e, old);
        }

        // Evaluated last, so that the swap wins only when it beats every single change.
        if (e2 >= 0 && old1 != old2) {
            editor.begin_batch();
            editor.assign(e1, old2);
            editor.assign(e2, old1);
            editor.end_batch();
            const Score candidate = editor.score();
            if (candidate > best) {
                best = candidate;
                best_is_swap = true;
            }
            editor.begin_batch();
            editor.assign(e1, old1);
            editor.assign(e2, old2);
            editor.end_batch();
        }

        if (best_is_swap) {
            editor.begin_batch();
            editor.assign(e1, old2);
            editor.assign(e2, old1);
            editor.end_batch();
            assignments_.push_back({e1, old1});
            assignments_.push_back({e2, old2});
            return true;
        }
        if (best_entity < 0) return false;
        editor.assign(best_entity, best_value);
        assignments_.push_back({best_entity, best_entity == e1 ? old1 : old2});
        return true;
    }

    // Scores every relocation of an element of `from` into `to` and calls visit(score, p, q,
    // element). `visit` must not read `from`: without previews the element is out of it. Trial
    // insertions go straight through the editor, because reindexing per candidate would be too
    // slow.
    template <typename Visit>
    void scan_relocations(Editor<Solution>& editor, int from, int to, Visit&& visit) {
        Solution& solution = editor.solution();
        const int from_size = Traits::list_size(solution, from);
        for (int p = 0; p < from_size && !throttle_.stopped(); ++p) {
            const int element = Traits::element_at(solution, from, p);
            const int to_size = Traits::list_size(solution, to);
            bool out = false;  // element taken out of `from` for the slow path
            for (int q = 0; q <= to_size && !throttle_.stopped(); ++q) {
                count_evaluation();
                if (!out) {
                    bool served = false;
                    const Score score = evaluate_with_preview(
                            editor,
                            [&](Objective<Solution>& c, Score& o) {
                                return Moves::preview(c, ListMove::segment(from, p, 1, to, q), o);
                            },
                            [&] {
                                editor.remove(from, p);
                                editor.insert(to, q, element);
                            },
                            [&] {
                                editor.remove(to, q);
                                editor.insert(from, p, element);
                            },
                            &served);
                    visit(score, p, q, element);
                    if (served) continue;
                    // Declined: score the remaining slots with the element taken out of `from`
                    // once.
                    editor.remove(from, p);
                    out = true;
                    continue;
                }
                editor.insert(to, q, element);
                visit(editor.score(), p, q, element);
                editor.remove(to, q);
            }
            if (out) editor.insert(from, p, element);
        }
    }

    // One pass: relocates between l1 and l2, both ways, and applies the best strictly improving
    // move. Returns whether anything was applied.
    bool best_relocate_between(Editor<Solution>& editor, const Score& current_score, int l1,
                               int l2) {
        Score best = current_score;
        int best_from = -1, best_pos = -1, best_to = -1, best_insert = -1;

        for (int direction = 0; direction < 2; ++direction) {
            const int from = direction == 0 ? l1 : l2;
            const int to = direction == 0 ? l2 : l1;
            scan_relocations(editor, from, to,
                             [&](const Score& candidate, int p, int q, int /*element*/) {
                                 if (candidate > best) {
                                     best = candidate;
                                     best_from = from;
                                     best_pos = p;
                                     best_to = to;
                                     best_insert = q;
                                 }
                             });
        }

        if (best_from < 0) return false;
        const ListMove move =
                ListMove::segment(best_from, best_pos, 1, best_to, best_insert,
                                  Traits::element_at(editor.solution(), best_from, best_pos));
        Moves::apply(editor, index_, move);
        applied_.push_back(move);
        return true;
    }

    // One pass over the granular neighbourhood of a route pair (Toth & Vigo 2003): applies the best
    // improving move. Every trial is reverted at once, so the element index stays current.
    bool best_granular_move(Editor<Solution>& editor, const Score& current_score, int l1, int l2) {
        Solution& solution = editor.solution();
        Score best = current_score;
        ListMove best_move;

        auto remember = [&](const Score& candidate, const ListMove& move) {
            if (candidate > best) {
                best = candidate;
                best_move = move;
            }
        };

        // Exchange(1,0): relocate an element between the two routes.
        for (int direction = 0; direction < 2; ++direction) {
            const int from = direction == 0 ? l1 : l2;
            const int to = direction == 0 ? l2 : l1;
            scan_relocations(editor, from, to,
                             [&](const Score& candidate, int p, int q, int element) {
                                 remember(candidate, ListMove::segment(from, p, 1, to, q, element));
                             });
        }

        // Exchange(1,1), between the routes and within each.
        consider_swaps(editor, l1, l2, remember);

        // 2-opt/2-opt inside either route.
        for (int list : {l1, l2}) {
            if (list == unordered_list_) continue;  // order carries no score
            const int size = Traits::list_size(solution, list);
            for (int first = 0; first + 1 < size && !throttle_.stopped(); ++first) {
                for (int last = first + 1; last < size && !throttle_.stopped(); ++last) {
                    const ListMove move = ListMove::reverse(
                            list, first, last, Traits::element_at(solution, list, first),
                            Traits::element_at(solution, list, last));
                    count_evaluation();
                    remember(Moves::evaluate(editor, index_, move), move);
                }
            }
        }

        // 2-opt*: exchange the tails at every pair of cuts, empty tails included.
        const int size1 = Traits::list_size(solution, l1);
        const int size2 = Traits::list_size(solution, l2);
        for (int cut1 = 0; cut1 <= size1 && !throttle_.stopped(); ++cut1) {
            for (int cut2 = 0; cut2 <= size2 && !throttle_.stopped(); ++cut2) {
                if (cut1 == size1 && cut2 == size2) continue;
                const ListMove move = ListMove::tail_swap(
                        l1, cut1, l2, cut2,
                        cut1 < size1 ? Traits::element_at(solution, l1, cut1) : -1,
                        cut2 < size2 ? Traits::element_at(solution, l2, cut2) : -1);
                count_evaluation();
                remember(Moves::evaluate(editor, index_, move), move);
            }
        }

        // Small CROSS-exchange. The segment length is bounded to keep the scan cheap.
        const int max_segment = std::max(1, list_max_segment_);
        for (int p1 = 0; p1 < size1 && !throttle_.stopped(); ++p1) {
            for (int len1 = 0; len1 <= max_segment && p1 + len1 <= size1; ++len1) {
                for (int p2 = 0; p2 < size2 && !throttle_.stopped(); ++p2) {
                    for (int len2 = 0; len2 <= max_segment && p2 + len2 <= size2; ++len2) {
                        if (len1 == 0 && len2 == 0) continue;
                        const ListMove move = ListMove::exchange(
                                l1, p1, len1, l2, p2, len2,
                                p1 < size1 ? Traits::element_at(solution, l1, p1) : -1,
                                p2 < size2 ? Traits::element_at(solution, l2, p2) : -1);
                        count_evaluation();
                        remember(Moves::evaluate(editor, index_, move), move);
                    }
                }
            }
        }

        // A scan cut short by the stop condition still applies the improvement it found.
        if (!best_move.valid()) return false;
        Moves::apply(editor, index_, best_move);
        applied_.push_back(best_move);
        return true;
    }

    template <typename Remember>
    void consider_swaps(Editor<Solution>& editor, int l1, int l2, Remember&& remember) {
        Solution& solution = editor.solution();
        const int size1 = Traits::list_size(solution, l1);
        const int size2 = Traits::list_size(solution, l2);

        for (int p1 = 0; p1 < size1 && !throttle_.stopped(); ++p1) {
            for (int p2 = 0; p2 < size2 && !throttle_.stopped(); ++p2) {
                const int e1 = Traits::element_at(solution, l1, p1);
                const int e2 = Traits::element_at(solution, l2, p2);
                const ListMove move = ListMove::swap(l1, p1, l2, p2, e1, e2);
                count_evaluation();
                remember(Moves::evaluate(editor, index_, move), move);
            }
        }

        // Within one route, apart from the cross-route loop because the pairs must avoid p == q.
        for (int list : {l1, l2}) {
            if (list == unordered_list_) continue;  // order carries no score
            const int size = Traits::list_size(solution, list);
            for (int p1 = 0; p1 + 1 < size && !throttle_.stopped(); ++p1) {
                for (int p2 = p1 + 1; p2 < size && !throttle_.stopped(); ++p2) {
                    const int e1 = Traits::element_at(solution, list, p1);
                    const int e2 = Traits::element_at(solution, list, p2);
                    const ListMove move = ListMove::swap(list, p1, list, p2, e1, e2);
                    count_evaluation();
                    remember(Moves::evaluate(editor, index_, move), move);
                }
            }
        }
    }

    // One scan can be thousands of evaluations, so the stop condition is asked through the
    // throttle.
    void count_evaluation() { throttle_.reached(++evaluations_); }

    ElementIndex<Solution>& index_;
    const Neighborhoods& nearby_;
    int max_sweeps_;
    const std::function<int(std::mt19937_64&)>& entity_hint_;
    bool advanced_list_;
    int list_max_segment_;
    int list_candidate_routes_;
    int unordered_list_;
    StopThrottle throttle_;
    std::int64_t evaluations_ = 0;
    std::vector<ListMove> applied_;        // sequence
    std::vector<Assignment> assignments_;  // assignment
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_DESCENT_HPP
