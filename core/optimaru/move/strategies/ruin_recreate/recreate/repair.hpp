// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/accept/hard_price.hpp"
#include "optimaru/construct/placement.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/preview_evaluation.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Ruins a set and rebuilds it, for the stagnation kick, ruin & recreate as a move, the iterated
// local search and route elimination. ruin() unassigns; recreate() puts everything back by cheapest
// insertion, or by regret-k when configured. The buffers are reused, so only the first repair
// allocates.
template <typename Solution>
class GreedyRepair {
    using Traits = SolutionTraits<Solution>;

public:
    // `unassigned_list` (sequence shape, -1 = none): the list the repair never places into.
    GreedyRepair(ElementIndex<Solution>& index, const Neighborhoods& nearby,
                 const RuinRecreateSettings& config, int unassigned_list = -1)
        : index_(index), nearby_(nearby), config_(config), unassigned_list_(unassigned_list) {}

    // Compares places at this price of a hard point (accept/hard_price.hpp); null: hard before
    // soft.
    void set_hard_price(const HardPrice* price) { hard_price_ = price; }

    // The list the repair is configured never to place into (-1 = none).
    int excluded_list() const { return unassigned_list_; }

    // Range-checked removal of duplicates and (assignment) of pinned entities. It keeps the order
    // on purpose: recreate() shuffles the set, whose result depends on its input order, and the
    // SISR and route ruins return contiguous runs.
    void dedupe(Editor<Solution>& editor, std::vector<int>& ruined, int n) {
        seen_.assign(static_cast<std::size_t>(n), 0);
        std::size_t kept = 0;
        for (int e : ruined) {
            if (e < 0 || e >= n || seen_[static_cast<std::size_t>(e)]) continue;
            seen_[static_cast<std::size_t>(e)] = 1;
            ruined[kept++] = e;
        }
        ruined.resize(kept);
        if constexpr (Traits::shape == Shape::Assignment) {  // never ruin a pinned entity
            ruined.erase(std::remove_if(ruined.begin(), ruined.end(),
                                        [&](int e) {
                                            return entity_is_pinned<Traits>(editor.solution(), e);
                                        }),
                         ruined.end());
        }
    }

    void ruin(Editor<Solution>& editor, const std::vector<int>& ruined) {
        if constexpr (Traits::shape == Shape::Assignment) {
            editor.begin_batch();
            for (int e : ruined) {
                if (Traits::value_of(editor.solution(), e) < 0) continue;
                editor.assign(e, -1);
            }
            editor.end_batch();
        } else {
            // Remember what came out of the excluded list. The repair must not lose an assignment,
            // but an element that was unassigned before may go back there, or a ruin that touches
            // the pool would force it onto a list at any cost. Only last time's flags are cleared,
            // so this is O(ruined).
            from_excluded_.resize(
                    static_cast<std::size_t>(Traits::element_count(editor.solution())), 0);
            for (int e : flagged_) from_excluded_[static_cast<std::size_t>(e)] = 0;
            flagged_.clear();
            for (int e : ruined) {
                if (index_.list_of(e) < 0) continue;  // defensive: already unassigned
                if (index_.list_of(e) == unassigned_list_) {
                    from_excluded_[static_cast<std::size_t>(e)] = 1;
                    flagged_.push_back(e);
                }
                index_.remove_at(editor, index_.list_of(e), index_.position_of(e));
            }
        }
    }

    // The list element e must not go to: none when this ruin took e out of it.
    int excluded_list_for(int e) const {
        if (e >= 0 && static_cast<std::size_t>(e) < from_excluded_.size() &&
            from_excluded_[static_cast<std::size_t>(e)]) {
            return -1;
        }
        return unassigned_list_;
    }

    // Reassigns everything in `ruined`. `exclude_list` (sequence shape, -1 = none) is off limits
    // for every placement, so that route elimination does not refill the list it just emptied.
    void recreate(Editor<Solution>& editor, std::vector<int> ruined, std::mt19937_64& rng,
                  int exclude_list = -1) {
        Solution& solution = editor.solution();
        random_shuffle(ruined.begin(), ruined.end(), rng);
        if constexpr (Traits::shape == Shape::Assignment) {
            // Assignment: plain best value, since every value is tried anyway.
            (void)exclude_list;
            const int value_count = Traits::value_count(solution);
            for (int e : ruined) optimaru::place_best_value(editor, e, value_count);
        } else {
            recreate_list(editor, std::move(ruined), rng, exclude_list);
        }
    }

    // Places one element at its cheapest position (route elimination reinserts one at a time).
    // `unassigned_list` replaces the configured exclusion for this element. Returns the list it
    // landed on.
    int insert_cheapest(Editor<Solution>& editor, int element, std::mt19937_64& rng,
                        int exclude_list, int unassigned_list) {
        RegretEntry entry;
        evaluate_placements(editor, element, 1, config_.blink_rate, rng, exclude_list,
                            unassigned_list, entry);
        if (!entry.evaluated) {
            // Nothing was scored. Every element must be in a list, so append it to the first one
            // allowed.
            const Solution& solution = editor.solution();
            const int list_count = Traits::list_count(solution);
            for (int l = 0; l < list_count; ++l) {
                if (l == exclude_list || l == unassigned_list) continue;
                index_.insert_at(editor, l, Traits::list_size(solution, l), element);
                return l;
            }
            // Only the configured exclusion is left (one vehicle plus the pool): use it.
            for (int l = 0; l < list_count; ++l) {
                if (l == exclude_list) continue;
                index_.insert_at(editor, l, Traits::list_size(solution, l), element);
                return l;
            }
            return -1;  // one list, and it is the excluded one: caller's bug
        }
        index_.insert_at(editor, entry.best_list, entry.best_position, element);
        return entry.best_list;
    }

private:
    // A candidate placement for a sequence element.
    struct Placement {
        int list;
        int position;
    };

    // A pending element's best placement, and how much worse its k-th choice is (its regret).
    struct RegretEntry {
        Score best_score;
        int best_list = 0;
        int best_position = 0;
        // Regret per score level, so that a large soft regret cannot outrank a hard one.
        std::int64_t regret_hard = 0;
        double regret_soft = 0.0;
        bool evaluated = false;
    };

    // Which placements to try for e. With nearby selection: the slots next to its assigned
    // neighbours, plus every list's end so that empty lists stay reachable, O(nearby size).
    // Without: every position.
    //
    // A known weakness: when all of e's neighbours are ruined too (after a route ruin, for one),
    // only the list ends are left, which are poor slots. Trying every position then was measured
    // and is worse overall, because it makes the largest repairs O(elements).
    void collect_candidates(const Solution& solution, int e, int exclude_list, int unassigned_list,
                            bool group_empty_lists, std::vector<Placement>& out) {
        out.clear();
        const int list_count = Traits::list_count(solution);
        if (nearby_.enabled()) {
            for (int nb : nearby_.of(e)) {
                const int list = index_.list_of(nb);
                if (list < 0) continue;  // neighbour currently ruined
                if (list == exclude_list || list == unassigned_list) continue;
                out.push_back({list, index_.position_of(nb)});
                out.push_back({list, index_.position_of(nb) + 1});
            }
            // The end of every list, but only the first empty list of each kind when the objective
            // scores alike lists alike (lists_alike).
            if (group_empty_lists) empty_kinds_.begin_pass(solution);
            for (int l = 0; l < list_count; ++l) {
                if (l == exclude_list || l == unassigned_list) continue;
                const int size = Traits::list_size(solution, l);
                if (size == 0 && group_empty_lists && !empty_kinds_.first_of_kind(l)) continue;
                out.push_back({l, size});
            }
        } else {
            // Without neighbourhoods every position of every list is tried, empty ones included.
            collect_every_position(solution, list_count, exclude_list, unassigned_list, out);
        }
    }

    static void collect_every_position(const Solution& solution, int list_count, int exclude_list,
                                       int unassigned_list, std::vector<Placement>& out) {
        for (int l = 0; l < list_count; ++l) {
            if (l == exclude_list || l == unassigned_list) continue;
            const int size = Traits::list_size(solution, l);
            for (int p = 0; p <= size; ++p) out.push_back({l, p});
        }
    }

    // Trial-inserts e at every candidate placement; records the best one and the regret against the
    // k-th best. `blink_rate`: each candidate after the first is skipped with this probability, so
    // that repeated kicks on the same hole rebuild it differently.
    void evaluate_placements(Editor<Solution>& editor, int e, int k, double blink_rate,
                             std::mt19937_64& rng, int exclude_list, int unassigned_list,
                             RegretEntry& entry) {
        Solution& solution = editor.solution();
        collect_candidates(solution, e, exclude_list, unassigned_list,
                           editor.objective().alike_lists_score_alike(), candidate_scratch_);

        top_scores_.clear();  // k best scores, descending; k is small
        entry.evaluated = false;
        for (const Placement& c : candidate_scratch_) {
            if (c.position > Traits::list_size(solution, c.list)) continue;
            if (entry.evaluated && blink_rate > 0.0 && random_unit(rng) < blink_rate) continue;
            const Score scored = evaluate_with_preview(
                    editor,
                    [&](Objective<Solution>& calc, Score& out) {
                        return calc.preview_insert(c.list, c.position, e, out);
                    },
                    [&] { editor.insert(c.list, c.position, e); },
                    [&] { editor.remove(c.list, c.position); });
            const Score score = hard_price_ ? hard_price_->priced(scored) : scored;

            if (!entry.evaluated || score > entry.best_score) {
                entry.best_score = score;
                entry.best_list = c.list;
                entry.best_position = c.position;
                entry.evaluated = true;
            }
            auto at = std::find_if(top_scores_.begin(), top_scores_.end(),
                                   [&](const Score& s) { return score > s; });
            if (at != top_scores_.end() || static_cast<int>(top_scores_.size()) < k) {
                top_scores_.insert(at, score);
                if (static_cast<int>(top_scores_.size()) > k) top_scores_.pop_back();
            }
        }

        if (static_cast<int>(top_scores_.size()) < k) {
            // Fewer options than k: place this element before anything narrows its choices further.
            entry.regret_hard = std::numeric_limits<std::int64_t>::max();
            entry.regret_soft = std::numeric_limits<double>::infinity();
            return;
        }
        entry.regret_hard = 0;
        entry.regret_soft = 0.0;
        for (std::size_t j = 1; j < top_scores_.size(); ++j) {
            entry.regret_hard += top_scores_[0].hard - top_scores_[j].hard;
            entry.regret_soft += top_scores_[0].soft - top_scores_[j].soft;
        }
    }

    // Regret ordering: place the element that loses the most by waiting.
    static bool more_urgent(const RegretEntry& a, const RegretEntry& b) {
        if (a.regret_hard != b.regret_hard) return a.regret_hard > b.regret_hard;
        if (a.regret_soft != b.regret_soft) return a.regret_soft > b.regret_soft;
        return a.best_score > b.best_score;
    }

    // Sequence repair. regret_k < 2 is cheapest insertion in random order; otherwise it places the
    // element with the widest gap between its best and k-th best placement first.
    //
    // An insertion into list L changes costs only inside L, so only the pending elements whose best
    // placement was in L are evaluated again.
    void recreate_list(Editor<Solution>& editor, std::vector<int> ruined, std::mt19937_64& rng,
                       int exclude_list) {
        const int k = config_.regret_k;
        if (k < 2) {
            for (int e : ruined) {
                if (insert_cheapest(editor, e, rng, exclude_list, excluded_list_for(e)) < 0) {
                    throw std::logic_error("GreedyRepair: no list may take a ruined element");
                }
            }
            return;
        }

        const std::size_t pending = ruined.size();
        regret_entries_.assign(pending, RegretEntry{});
        placed_.assign(pending, 0);
        for (std::size_t round = 0; round < pending; ++round) {
            std::size_t choice = pending;
            for (std::size_t i = 0; i < pending; ++i) {
                if (placed_[i]) continue;
                if (!regret_entries_[i].evaluated) {
                    evaluate_placements(editor, ruined[i], k, config_.blink_rate, rng, exclude_list,
                                        excluded_list_for(ruined[i]), regret_entries_[i]);
                }
                if (choice == pending || more_urgent(regret_entries_[i], regret_entries_[choice])) {
                    choice = i;
                }
            }
            // Every element has at least one admissible slot, so the winner was scored. Should a
            // caller exclude the last list, insert_cheapest's fallback still places it.
            int winner_list;
            if (regret_entries_[choice].evaluated) {
                winner_list = regret_entries_[choice].best_list;
                index_.insert_at(editor, winner_list, regret_entries_[choice].best_position,
                                 ruined[choice]);
            } else {
                winner_list = insert_cheapest(editor, ruined[choice], rng, exclude_list,
                                              excluded_list_for(ruined[choice]));
                if (winner_list < 0) {
                    // Every list excluded is a configuration error; losing the element would
                    // corrupt the solution.
                    throw std::logic_error("GreedyRepair: no list may take a ruined element");
                }
            }
            placed_[choice] = 1;
            for (std::size_t i = 0; i < pending; ++i) {
                if (!placed_[i] && regret_entries_[i].best_list == winner_list) {
                    regret_entries_[i].evaluated = false;
                }
            }
        }
    }

    ElementIndex<Solution>& index_;
    const Neighborhoods& nearby_;
    const RuinRecreateSettings& config_;
    const HardPrice* hard_price_ = nullptr;
    int unassigned_list_;

    // Scratch, reused across repairs so a repair allocates nothing.
    std::vector<Placement> candidate_scratch_;
    EmptyListKinds<Traits, Solution> empty_kinds_;
    std::vector<Score> top_scores_;
    std::vector<RegretEntry> regret_entries_;
    std::vector<char> placed_;
    std::vector<char> seen_;
    std::vector<char> from_excluded_;
    std::vector<int> flagged_;  // elements set in from_excluded_ by the last ruin
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RECREATE_REPAIR_HPP
