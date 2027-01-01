// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_EJECTION_CHAIN_HPP
#define OPTIMARU_MOVE_STRATEGIES_EJECTION_CHAIN_HPP

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <random>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/move/small/list_move.hpp"
#include "optimaru/stop/stop_throttle.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Ejection chain (sequence shape only): breaks a hard constraint on purpose, then repairs it, as
// one move. On a tightly packed instance the only way to make room is a chain of swaps, each of
// which is worse alone.
//
//  1. Seed. Half the time, when the unassigned list is not empty, insert one of its elements at
//     its best position in another list, even if that breaks a hard constraint. Otherwise relocate
//     a random element to the nearby position with the best soft score among those that break one.
//     The repair may not put the element back.
//  2. Repair. While the hard score is below where it started, apply the best strictly
//     hard-improving relocate or swap out of the lists last touched, into the lists of nearby
//     neighbours.
//  3. Once the hard score is back, the acceptor judges the result. A chain that stalls, hits its
//     step cap or uses up its evaluations is undone and counts as not applied.
//
// The repair never moves anything into the unassigned list; that would only trade one unassigned
// element for another.
template <typename Solution>
class EjectionChain final : public MoveOperator<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    EjectionChain(ElementIndex<Solution>& index, const Neighborhoods& nearby, int unassigned_list,
                  int max_steps, int candidate_lists, std::int64_t max_evaluations)
        : index_(index),
          nearby_(nearby),
          unassigned_list_(unassigned_list),
          max_steps_(std::max(1, max_steps)),
          candidate_lists_(std::max(1, candidate_lists)),
          max_evaluations_(std::max<std::int64_t>(1, max_evaluations)) {}

    const char* name() const override { return "ejectionChain"; }

    bool apply(OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        applied_.clear();
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)ctx;
            (void)rng;
            (void)entities;
            return false;
        } else {
            Editor<Solution>& editor = ctx.editor;
            const Solution& solution = editor.solution();
            if (Traits::list_count(solution) < 2 || !nearby_.enabled()) return false;

            const Score start = editor.score();
            evaluations_ = 0;
            // Not always from the pool: an element that can never be placed would sink every
            // attempt.
            const bool from_unassigned = has_unassigned(solution) && random_index(rng, 2) == 0;
            const bool seeded = from_unassigned ? seed_from_unassigned(editor, rng)
                                                : seed_infeasible_relocate(editor, rng, start);
            if (!seeded) return false;
            seed_element_ = applied_.front().element1;
            seed_origin_ = applied_.front().l1;

            Score current = editor.score();
            // The evaluation budget alone can take seconds where a preview costs O(route), so the
            // repair also asks the stop condition.
            throttle_.reset(ctx.stop_requested);
            for (int step = 0; step < max_steps_ && current.hard < start.hard &&
                               evaluations_ < max_evaluations_ && !throttle_.reached(evaluations_);
                 ++step) {
                if (!best_repair(editor, current)) break;
                current = editor.score();
            }
            if (current.hard < start.hard) {
                undo_all(editor);
                return false;
            }

            entities.clear();
            for (const ListMove& op : applied_) {
                entities.push_back(op.element1);
                if (op.kind == ListMove::Kind::Swap) entities.push_back(op.element2);
            }
            return true;
        }
    }

    void undo_last(OperatorContext<Solution>& ctx) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            (void)ctx;
        } else {
            undo_all(ctx.editor);
        }
    }

private:
    using Moves = ListMoves<Solution>;

    struct Slot {
        int list;
        int position;
    };

    // A chain's operations are ListMoves: a Segment of length 1 (element1 from (l1, p1) to (l2,
    // p2)) or a Swap (element1 at (l1, p1) with element2 at (l2, p2)).

    bool has_unassigned(const Solution& solution) const {
        return unassigned_list_ >= 0 && unassigned_list_ < Traits::list_count(solution) &&
               Traits::list_size(solution, unassigned_list_) > 0;
    }

    void undo_all(Editor<Solution>& editor) {
        for (auto it = applied_.rbegin(); it != applied_.rend(); ++it) {
            Moves::undo(editor, index_, *it);
        }
        applied_.clear();
    }

    // Score with `op` applied. Relocations always cross lists here, so `p2` indexes the target list
    // as it is now.
    Score evaluate(Editor<Solution>& editor, const ListMove& op) {
        return Moves::evaluate(editor, index_, op);
    }

    // Relocation targets for `e`: the slots beside its nearby neighbours in other lists, plus each
    // such list's end. `from` and the unassigned list are never targets.
    void collect_relocations(const Solution& solution, int e, int from) {
        relocations_.clear();
        lists_.clear();
        for (int nb : nearby_.of(e)) {
            const int list = index_.list_of(nb);
            if (list < 0 || list == from || list == unassigned_list_) continue;
            const bool known = std::find(lists_.begin(), lists_.end(), list) != lists_.end();
            if (!known) {
                if (static_cast<int>(lists_.size()) >= candidate_lists_) continue;
                lists_.push_back(list);
            }
            add_slot({list, index_.position_of(nb)});
            add_slot({list, index_.position_of(nb) + 1});
        }
        for (int list : lists_) add_slot({list, Traits::list_size(solution, list)});
    }

    // Neighbours next to each other share a slot; score each slot once.
    void add_slot(const Slot& slot) {
        for (const Slot& known : relocations_) {
            if (known.list == slot.list && known.position == slot.position) return;
        }
        relocations_.push_back(slot);
    }

    bool seed_from_unassigned(Editor<Solution>& editor, std::mt19937_64& rng) {
        const Solution& solution = editor.solution();
        const int size = Traits::list_size(solution, unassigned_list_);
        const int p1 = random_index(rng, size);
        const int e = Traits::element_at(solution, unassigned_list_, p1);

        bool found = false;
        ListMove best{};
        Score best_score;
        // Targets never include the unassigned list, so it does not matter whether `e` has been
        // taken out yet.
        collect_relocations(solution, e, unassigned_list_);
        // All its neighbours are unassigned: try every list's end.
        if (relocations_.empty()) {
            for (int l = 0; l < Traits::list_count(solution); ++l) {
                if (l != unassigned_list_)
                    relocations_.push_back({l, Traits::list_size(solution, l)});
            }
        }
        for (const Slot& slot : relocations_) {
            if (slot.position > Traits::list_size(solution, slot.list)) continue;
            const ListMove op =
                    ListMove::segment(unassigned_list_, p1, 1, slot.list, slot.position, e);
            const Score score = evaluate(editor, op);
            ++evaluations_;
            if (!found || score > best_score) {
                found = true;
                best_score = score;
                best = op;
            }
        }
        if (!found) return false;
        Moves::apply(editor, index_, best);
        applied_.push_back(best);
        return true;
    }

    // The best-soft relocation of a random element among those that break a hard constraint and
    // improve the soft score. Declines when there is none.
    bool seed_infeasible_relocate(Editor<Solution>& editor, std::mt19937_64& rng,
                                  const Score& start) {
        const Solution& solution = editor.solution();
        const int element_count = Traits::element_count(solution);
        if (element_count < 2) return false;
        // A few draws to find a routed element, since the pool may be large.
        int e = -1;
        int from = -1;
        for (int draw = 0; draw < 8 && (from < 0 || from == unassigned_list_); ++draw) {
            e = random_index(rng, element_count);
            from = index_.list_of(e);
        }
        if (from < 0 || from == unassigned_list_) return false;
        const int p1 = index_.position_of(e);

        bool found = false;
        ListMove best{};
        double best_soft = start.soft;
        collect_relocations(solution, e, from);
        for (const Slot& slot : relocations_) {
            if (slot.position > Traits::list_size(solution, slot.list)) continue;
            const ListMove op = ListMove::segment(from, p1, 1, slot.list, slot.position, e);
            const Score score = evaluate(editor, op);
            ++evaluations_;
            if (score.hard < start.hard && score.soft > best_soft) {
                found = true;
                best_soft = score.soft;
                best = op;
            }
        }
        if (!found) return false;
        Moves::apply(editor, index_, best);
        applied_.push_back(best);
        return true;
    }

    // One repair step: the best strictly hard-improving relocate or swap out of the lists the
    // previous operation touched.
    bool best_repair(Editor<Solution>& editor, const Score& current) {
        const Solution& solution = editor.solution();
        const ListMove& last = applied_.back();
        active_.clear();
        active_.push_back(last.l2);
        if (last.l1 != last.l2 && last.l1 != unassigned_list_) active_.push_back(last.l1);

        bool found = false;
        ListMove best{};
        Score best_score = current;
        auto consider = [&](const ListMove& op) {
            if (evaluations_ >= max_evaluations_ || returns_seed(op)) return;
            // collect_relocations and lists_ skip the unassigned list.
            assert(op.l2 != unassigned_list_);
            ++evaluations_;
            const Score score = evaluate(editor, op);
            if (score.hard > current.hard && (!found || score > best_score)) {
                found = true;
                best_score = score;
                best = op;
            }
        };

        for (int a : active_) {
            for (int p1 = 0; p1 < Traits::list_size(solution, a); ++p1) {
                // Out of budget: the chain will be undone, stop scanning.
                if (evaluations_ >= max_evaluations_) break;
                const int e = Traits::element_at(solution, a, p1);
                collect_relocations(solution, e, a);
                // Positions are measured with e still in place; removing it shifts nothing in
                // another list.
                for (const Slot& slot : relocations_) {
                    consider(ListMove::segment(a, p1, 1, slot.list, slot.position, e));
                }
                // Swap partners: every element of the candidate lists while those are no more than
                // the nearby size, else e's nearby neighbours on them. So one step stays O(L x
                // nearby), and on short routes a partner outside the neighbourhood is still found.
                int partner_count = 0;
                for (int list : lists_) partner_count += Traits::list_size(solution, list);
                if (partner_count <= static_cast<int>(nearby_.of(e).size())) {
                    for (int list : lists_) {
                        for (int p2 = 0; p2 < Traits::list_size(solution, list); ++p2) {
                            if (evaluations_ >= max_evaluations_) break;
                            consider(ListMove::swap(a, p1, list, p2, e,
                                                    Traits::element_at(solution, list, p2)));
                        }
                    }
                } else {
                    for (int nb : nearby_.of(e)) {
                        if (evaluations_ >= max_evaluations_) break;
                        const int list = index_.list_of(nb);
                        if (std::find(lists_.begin(), lists_.end(), list) == lists_.end()) continue;
                        consider(ListMove::swap(a, p1, list, index_.position_of(nb), e, nb));
                    }
                }
            }
        }
        if (!found) return false;
        Moves::apply(editor, index_, best);
        applied_.push_back(best);
        return true;
    }

    // Whether `op` puts the seeded element back on the list it came from: it would beat every other
    // repair and turn the chain into a no-op.
    bool returns_seed(const ListMove& op) const {
        if (op.element1 == seed_element_ && op.l2 == seed_origin_) return true;
        return op.kind == ListMove::Kind::Swap && op.element2 == seed_element_ &&
               op.l1 == seed_origin_;
    }

    ElementIndex<Solution>& index_;
    const Neighborhoods& nearby_;
    int unassigned_list_;
    int max_steps_;
    int candidate_lists_;
    std::int64_t max_evaluations_;
    std::int64_t evaluations_ = 0;
    StopThrottle throttle_;
    int seed_element_ = -1;
    int seed_origin_ = -1;

    std::vector<ListMove> applied_;
    std::vector<Slot> relocations_;
    std::vector<int> lists_;
    std::vector<int> active_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_EJECTION_CHAIN_HPP
