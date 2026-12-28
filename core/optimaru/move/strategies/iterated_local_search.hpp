// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_ITERATED_LOCAL_SEARCH_HPP
#define OPTIMARU_MOVE_STRATEGIES_ITERATED_LOCAL_SEARCH_HPP

#include <algorithm>
#include <memory>
#include <cstdint>
#include <functional>
#include <random>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/select/scheme.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/removal_gain.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/count.hpp"
#include "optimaru/move/strategies/granular_local_search.hpp"
#include "optimaru/move/small/list_move.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// One iteration of an iterated local search as a move: a small ruin from the adaptive pool, the
// greedy repair, then GranularLocalSearch over the touched lists. The acceptor judges the local
// optimum; a rejected iteration is undone from a snapshot. The first iteration skips the ruin and
// only descends.
//
// Its ruin and repair selections are its own, because an outcome judged after the descent must not
// train the weights of the kick and the ruin & recreate move.
//
// Declines on an objective without previews, where a descent would take seconds.
template <typename Solution>
class IteratedLocalSearchMove final : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;
    using Snapshot = SolutionSnapshot<Solution>;

public:
    IteratedLocalSearchMove(ElementIndex<Solution>& index, RepairPool<Solution>& repairs,
                            GranularLocalSearch<Solution>& local_search,
                            const std::vector<RuinOperator<Solution>*>& ruins,
                            OperatorSelectionScheme& ruin_selector, int min_ruin, int max_ruin,
                            int exclude_list, std::int64_t max_evaluations)
        : index_(index),
          repairs_(repairs),
          repair_(repairs.greedy()),
          repair_selector_(repairs.make_selector()),
          local_search_(local_search),
          ruins_(ruins),
          ruin_selector_(ruin_selector),
          min_ruin_(std::max(1, min_ruin)),
          max_ruin_(std::max(min_ruin_, max_ruin)),
          exclude_list_(exclude_list),
          max_evaluations_(max_evaluations) {}

    const char* name() const override { return "iteratedLocalSearch"; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)ctx;
            (void)rng;
            (void)entities;
            return false;
        } else {
            Editor<Solution>& editor = ctx.editor;
            Solution& solution = editor.solution();
            const int n = ruin_candidate_count(ctx);
            if (n < 2 || ruins_.empty() || !ctx.nearby.enabled()) return false;
            if (!editor.objective().has_previews()) return false;
            // An objective may preview in general but decline most moves for this plan. After two
            // descents in a row cut by kMaxDeclined, sit out a growing number of draws (backoff_),
            // then try again.
            if (backoff_ > 0) {
                --backoff_;
                return false;
            }

            Snapshot::capture(before_, solution);
            drawn_ruin_ = -1;
            drawn_repair_ = -1;
            if (!polished_) {
                polished_ = true;
                local_search_.mark_all(solution);
                entities.clear();
            } else {
                // Other operators and rejected iterations changed lists the descent has not seen:
                // mark every list that differs from the previous iteration's result, or with
                // mark_near only the elements with new neighbours.
                const bool near = local_search_.mark_near();
                Snapshot::for_each_changed_list(solution, after_, [&](int l) {
                    if (near && l == exclude_list_) return;  // the pool is not examined
                    if (near)
                        local_search_.mark_changed(solution, recorded(after_, l), l);
                    else
                        local_search_.mark_list(solution, l);
                });
                const int span = max_ruin_ - min_ruin_ + 1;
                const int ruin_count = clamp_ruin_count(min_ruin_ + random_index(rng, span), n);
                drawn_ruin_ = ruin_selector_.select(rng);
                std::vector<int> ruined =
                        ruins_[drawn_ruin_]->select_ruin_set(ctx, ruin_count, rng);
                repair_.dedupe(editor, ruined, n);
                if (ruined.empty()) {
                    // Nothing to do, but the marked lists were seen: record the state.
                    Snapshot::capture(after_, solution);
                    return false;
                }
                if (!near) {
                    for (int e : ruined) local_search_.mark_list(solution, index_.list_of(e));
                }
                repair_.ruin(editor, ruined);
                drawn_repair_ = repairs_.select(repair_selector_.get(), rng);
                repairs_.recreate(drawn_repair_, editor, ruined, rng, ctx.stop_requested);
                if (near) {
                    Snapshot::for_each_changed_list(solution, before_, [&](int l) {
                        if (l == exclude_list_) return;  // the pool is not examined
                        local_search_.mark_changed(solution, recorded(before_, l), l);
                    });
                } else {
                    for (int e : ruined) local_search_.mark_list(solution, index_.list_of(e));
                }
            }
            local_search_.run(editor, rng, exclude_list_, max_evaluations_, ctx.stop_requested);
            if (local_search_.declined() >= GranularLocalSearch<Solution>::kMaxDeclined) {
                if (++slow_descents_ >= kMaxSlowDescents) {
                    slow_descents_ = 0;
                    backoff_ = backoff_length_;
                    backoff_length_ = std::min(backoff_length_ * 2, kMaxBackoffDraws);
                }
            } else {
                slow_descents_ = 0;
                backoff_length_ = kFirstBackoffDraws;
            }
            Snapshot::capture(after_, solution);
            // The elements of every changed list, for the entity tabu. Nothing changed: not a move,
            // and the ruin is not credited.
            entities.clear();
            Snapshot::append_changed_elements(solution, before_, entities);
            if (entities.empty()) {
                drawn_ruin_ = -1;
                drawn_repair_ = -1;
                return false;
            }
            return true;
        }
    }

    // Restores only the lists that differ from the snapshot, through the editor's list hooks.
    void undo_last(OperatorContext<Solution>& ctx) override {
        if constexpr (Traits::shape == Shape::Sequence) {
            Editor<Solution>& editor = ctx.editor;
            Solution& solution = editor.solution();
            const bool near = local_search_.mark_near();
            Snapshot::for_each_changed_list(solution, before_, [&](int l) {
                if (near) GranularLocalSearch<Solution>::copy_list(solution, l, rejected_);
                Snapshot::restore_list(editor, before_, l);
                index_.reindex(solution, l);
                // Back in a state the descent never examined: mark it again.
                if (!near)
                    local_search_.mark_list(solution, l);
                else if (l != exclude_list_)  // the pool is not examined
                    local_search_.mark_changed(solution, rejected_, l);
            });
        } else {
            Snapshot::restore(ctx.editor, before_);
        }
        std::swap(after_, before_);  // the restored state is what the lists look like now
    }

    void outcome(MoveOutcome outcome) override {
        if (drawn_ruin_ >= 0) ruin_selector_.update(drawn_ruin_, outcome);
        RepairPool<Solution>::update(repair_selector_.get(), drawn_repair_, outcome);
    }

private:
    // A list's contents in a snapshot (empty for a list the snapshot does not hold).
    static const std::vector<int>& recorded(const Snapshot& snap, int l) {
        static const std::vector<int> none;
        return l >= 0 && l < static_cast<int>(snap.lists.size())
                       ? snap.lists[static_cast<std::size_t>(l)]
                       : none;
    }

    ElementIndex<Solution>& index_;
    RepairPool<Solution>& repairs_;
    GreedyRepair<Solution>& repair_;
    std::unique_ptr<OperatorSelectionScheme> repair_selector_;  // nullptr: greedy only
    GranularLocalSearch<Solution>& local_search_;
    const std::vector<RuinOperator<Solution>*>& ruins_;
    OperatorSelectionScheme& ruin_selector_;
    int min_ruin_;
    int max_ruin_;
    int exclude_list_;
    std::int64_t max_evaluations_;
    // Descents in a row cut short by kMaxDeclined, the draws left to sit out, and the length of the
    // next sit-out: it doubles from 64 up to kMaxBackoffDraws (about a second of ordinary moves)
    // and resets once a descent completes.
    int slow_descents_ = 0;
    int backoff_ = 0;
    int backoff_length_ = kFirstBackoffDraws;
    static constexpr int kMaxSlowDescents = 2;
    static constexpr int kFirstBackoffDraws = 64;
    static constexpr int kMaxBackoffDraws = 1 << 16;
    int drawn_ruin_ = -1;
    int drawn_repair_ = -1;
    bool polished_ = false;
    SolutionSnapshot<Solution> before_;
    SolutionSnapshot<Solution> after_;  // the lists as the last iteration left them
    std::vector<int> rejected_;         // undo_last's copy of a list before its restore (mark_near)
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_ITERATED_LOCAL_SEARCH_HPP
