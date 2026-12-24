// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_GRANULAR_LOCAL_SEARCH_HPP
#define OPTIMARU_MOVE_STRATEGIES_GRANULAR_LOCAL_SEARCH_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/move/small/list_move.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// GranularLocalSearch — first-improvement descent to a local optimum (sequence)
// ---------------------------------------------------------------------------
// The neighbourhood of the HGS / SISR / AILS family of VRP solvers: for every
// element u and every nearby v, the handful of moves that reconnect u next to
// v — relocate (before/after), swap, 2-opt within a list, 2-opt* across lists,
// Or-opt segments and small CROSS exchanges — plus the relocation of u into an
// empty list. The first improving move (by more than rounding noise:
// `improves` in score.hpp) is applied and the search goes on
// until no element has one left ("don't look bits": an element is only
// re-examined after one of the lists it touches has changed).
//
// Every candidate is scored through the objective's previews, so one
// evaluation is O(1) on an objective that implements them, and the whole
// descent is O(elements x nearby) per pass. Without previews it still works
// (apply / score / undo), just slowly.
//
// The excluded list (an unassigned pool) is neither a source nor a target:
// moving elements in or out of it is the repair's and the ejection chain's
// job, where hard feasibility is judged as a whole.
template <typename Solution>
class GranularLocalSearch {
    using Traits = SolutionTraits<Solution>;

public:
    GranularLocalSearch(ElementIndex<Solution>& index, const Neighborhoods& nearby, int max_segment)
        : index_(index),
          nearby_(nearby),
          max_segment_(std::clamp(max_segment, 1, ListMove::kMaxSegment)) {}

    // Every element is re-examined on the next run().
    void mark_all(const Solution& solution) {
        dirty_.assign(static_cast<std::size_t>(Traits::element_count(solution)), 1);
    }

    // Mark only the elements next to a change (the ones a change gave a new predecessor or
    // successor, mark_changed) instead of whole lists: the "promising nodes" of the localized
    // local searches of the routing literature (selective vertex caching, Accorsi & Vigo 2021).
    void set_mark_near(bool on) { mark_near_ = on; }
    bool mark_near() const { return mark_near_; }

    // Whether `e` is marked for the next run(), and no element marked (for tests).
    bool marked(int e) const {
        return e >= 0 && e < static_cast<int>(dirty_.size()) && dirty_[static_cast<std::size_t>(e)];
    }
    void unmark_all(const Solution& solution) {
        dirty_.assign(static_cast<std::size_t>(Traits::element_count(solution)), 0);
    }

    // The elements of list `l` whose predecessor or successor differs from `old` (the list's
    // earlier contents), and the ones new to it, are re-examined on the next run(): every element
    // a change gave a new neighbour, whatever the change was.
    void mark_changed(const Solution& solution, const std::vector<int>& old, int l) {
        if (l < 0) return;
        const std::size_t count = static_cast<std::size_t>(Traits::element_count(solution));
        dirty_.resize(count, 1);
        if (old_pred_.size() != count) {
            old_pred_.assign(count, -1);
            old_succ_.assign(count, -1);
            seen_.assign(count, 0);
        }
        ++stamp_;
        const int old_size = static_cast<int>(old.size());
        for (int p = 0; p < old_size; ++p) {
            const auto e = static_cast<std::size_t>(old[static_cast<std::size_t>(p)]);
            seen_[e] = stamp_;
            old_pred_[e] = p > 0 ? old[static_cast<std::size_t>(p - 1)] : -1;
            old_succ_[e] = p + 1 < old_size ? old[static_cast<std::size_t>(p + 1)] : -1;
        }
        const int size = Traits::list_size(solution, l);
        int pred = -1;
        for (int p = 0; p < size; ++p) {
            const int e = Traits::element_at(solution, l, p);
            const int succ = p + 1 < size ? Traits::element_at(solution, l, p + 1) : -1;
            const auto i = static_cast<std::size_t>(e);
            if (seen_[i] != stamp_ || old_pred_[i] != pred || old_succ_[i] != succ) dirty_[i] = 1;
            pred = e;
        }
    }

    // The contents of list `l`, into `out`.
    static void copy_list(const Solution& solution, int l, std::vector<int>& out) {
        out.clear();
        if (l < 0) return;
        const int size = Traits::list_size(solution, l);
        for (int p = 0; p < size; ++p) out.push_back(Traits::element_at(solution, l, p));
    }

    // The elements of `list` are re-examined on the next run().
    void mark_list(const Solution& solution, int list) {
        if (list < 0) return;
        dirty_.resize(static_cast<std::size_t>(Traits::element_count(solution)), 1);
        const int size = Traits::list_size(solution, list);
        for (int p = 0; p < size; ++p) {
            dirty_[static_cast<std::size_t>(Traits::element_at(solution, list, p))] = 1;
        }
    }

    // Descend until no marked element has an improving move, or the
    // evaluation budget is spent. Returns the number of moves applied.
    // `stop_requested` (may be null) is the solver's stop condition, consulted
    // through a StopThrottle: a preview on a plan with waiting or on a
    // decomposed objective costs O(route), so the evaluation budget alone
    // would let one descent run seconds past the time limit.
    int run(Editor<Solution>& editor, std::mt19937_64& rng, int exclude_list,
            std::int64_t max_evaluations, const std::function<bool()>* stop_requested = nullptr) {
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)editor;
            (void)rng;
            (void)exclude_list;
            (void)max_evaluations;
            (void)stop_requested;
            return 0;
        } else {
            if (!nearby_.enabled()) return 0;
            const Solution& solution = editor.solution();
            const int element_count = Traits::element_count(solution);
            dirty_.resize(static_cast<std::size_t>(element_count), 1);
            order_.resize(static_cast<std::size_t>(element_count));
            for (int e = 0; e < element_count; ++e) order_[static_cast<std::size_t>(e)] = e;
            evaluations_ = 0;
            declined_ = 0;
            exclude_list_ = exclude_list;
            int applied = 0;
            bool any = true;
            // Declined previews are scored by applying the move, O(list) each;
            // a descent that keeps hitting them stops early so one iteration
            // cannot run far past the time limit, which is only read between
            // steps. The stop condition itself is asked through the throttle
            // for the same reason.
            throttle_.reset(stop_requested);
            auto exhausted = [&] {
                return throttle_.reached(evaluations_) || evaluations_ >= max_evaluations ||
                       declined_ >= kMaxDeclined;
            };
            while (any && !exhausted()) {
                any = false;
                random_shuffle(order_.begin(), order_.end(), rng);
                for (int u : order_) {
                    if (exhausted()) break;
                    if (!dirty_[static_cast<std::size_t>(u)]) continue;
                    dirty_[static_cast<std::size_t>(u)] = 0;
                    const int lu = index_.list_of(u);
                    if (lu < 0 || lu == exclude_list) continue;
                    if (improve_around(editor, u)) {
                        ++applied;
                        any = true;
                    }
                }
            }
            return applied;
        }
    }

    std::int64_t declined() const { return declined_; }

    // Slow-path (declined-preview) evaluations one run() tolerates: at an
    // O(list) apply/score/undo each this is on the order of a tenth of a
    // second on 25-stop routes.
    static constexpr std::int64_t kMaxDeclined = 20000;

private:
    using Moves = ListMoves<Solution>;

    // Score of the solution after `m` (see ListMoves::evaluate); a declined
    // preview is counted against kMaxDeclined.
    Score evaluate(Editor<Solution>& editor, const ListMove& m) {
        ++evaluations_;
        bool served = false;
        const Score score = Moves::evaluate(editor, index_, m, &served);
        if (!served) ++declined_;
        return score;
    }

    // The first improving move around u, applied. Both lists it touched are
    // marked so their elements get another look.
    bool improve_around(Editor<Solution>& editor, int u) {
        const Solution& solution = editor.solution();
        const Score current = editor.score();
        const int lu = index_.list_of(u);
        const int pu = index_.position_of(u);
        const int su = Traits::list_size(solution, lu);

        auto try_move = [&](const ListMove& m) {
            if (improves(evaluate(editor, m), current)) {
                if (mark_near_) {
                    copy_list(editor.solution(), m.l1, before1_);
                    if (m.l2 != m.l1) copy_list(editor.solution(), m.l2, before2_);
                    Moves::apply(editor, index_, m);
                    mark_changed(editor.solution(), before1_, m.l1);
                    if (m.l2 != m.l1) mark_changed(editor.solution(), before2_, m.l2);
                } else {
                    Moves::apply(editor, index_, m);
                    mark_list(editor.solution(), m.l1);
                    mark_list(editor.solution(), m.l2);
                }
                return true;
            }
            return false;
        };

        // Into an empty list: the one move no neighbour of u suggests. One
        // empty list of each kind is tried (lists_alike in solution_traits.hpp)
        // when the objective scores alike lists alike: lists need not be
        // interchangeable (a heterogeneous fleet), but the empty lists of one
        // kind then all give the move the same score.
        bool moved = false;
        const bool grouped = editor.objective().alike_lists_score_alike();
        empty_kinds_.for_each_empty(solution, lu, exclude_list_, grouped, [&](int l) {
            moved = try_move(ListMove::segment(lu, pu, 1, l, 0));
            return moved;
        });
        if (moved) return true;

        for (int v : nearby_.of(u)) {
            const int lv = index_.list_of(v);
            if (lv < 0 || lv == exclude_list_) continue;
            const int pv = index_.position_of(v);
            const int sv = Traits::list_size(solution, lv);
            const bool same = lu == lv;

            // Relocate u after v, and before v.
            {
                const int after = same ? (pv < pu ? pv + 1 : pv) : pv + 1;
                if (!(same && after == pu)) {
                    if (try_move(ListMove::segment(lu, pu, 1, lv, after))) return true;
                }
                const int before = same ? (pv < pu ? pv : pv - 1) : pv;
                if (!(same && before == pu)) {
                    if (try_move(ListMove::segment(lu, pu, 1, lv, before))) return true;
                }
            }
            // Swap u and v.
            if (try_move(ListMove::swap(lu, pu, lv, pv))) return true;

            if (same) {
                // 2-opt: reverse the stretch between u and v, either way round.
                const int a = std::min(pu, pv), b = std::max(pu, pv);
                if (b - a >= 2) {
                    if (try_move(ListMove::reverse(lu, a + 1, b))) return true;
                    if (try_move(ListMove::reverse(lu, a, b - 1))) return true;
                }
            } else {
                // 2-opt*: exchange the tails after u and v, or before them.
                if (pu + 1 < su || pv + 1 < sv) {
                    if (try_move(ListMove::tail_swap(lu, pu + 1, lv, pv + 1))) return true;
                }
                if (try_move(ListMove::tail_swap(lu, pu, lv, pv))) return true;
                // CROSS: the pair starting at u against v, or v's pair.
                if (pu + 1 < su) {
                    if (try_move(ListMove::exchange(lu, pu, 2, lv, pv, 1))) return true;
                    if (pv + 1 < sv) {
                        if (try_move(ListMove::exchange(lu, pu, 2, lv, pv, 2))) return true;
                    }
                }
                if (pv + 1 < sv) {
                    if (try_move(ListMove::exchange(lu, pu, 1, lv, pv, 2))) return true;
                }
            }
            // Or-opt: the segment starting at u, relocated after v.
            for (int len = 2; len <= max_segment_ && pu + len <= su; ++len) {
                if (same && pv >= pu && pv < pu + len) continue;  // v inside the segment
                const int at = same ? (pv < pu ? pv + 1 : pv + 1 - len) : pv + 1;
                if (same && at == pu) continue;
                if (try_move(ListMove::segment(lu, pu, len, lv, at))) return true;
            }
        }
        return false;
    }

    ElementIndex<Solution>& index_;
    const Neighborhoods& nearby_;
    int max_segment_;
    bool mark_near_ = false;
    EmptyListKinds<Traits, Solution> empty_kinds_;
    // mark_changed's scratch: the earlier neighbours of the elements of the old list, stamped.
    std::vector<int> old_pred_, old_succ_, before1_, before2_;
    std::vector<std::uint64_t> seen_;
    std::uint64_t stamp_ = 0;
    int exclude_list_ = -1;
    std::int64_t evaluations_ = 0;
    StopThrottle throttle_;
    std::int64_t declined_ = 0;
    std::vector<char> dirty_;
    std::vector<int> order_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_GRANULAR_LOCAL_SEARCH_HPP
