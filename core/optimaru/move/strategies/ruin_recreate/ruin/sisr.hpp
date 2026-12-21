// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_SISR_HPP
#define OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_SISR_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin/random.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// SISR ruin — Slack Induction by Substring Removal
// ---------------------------------------------------------------------------
// Implements SISR (Christiaens & Vanden Berghe, 2020). Instead of removing
// scattered customers, it removes *substrings*
// of consecutive elements from several nearby routes at once: pick a seed
// element, walk its nearest neighbours, and from each neighbour's list cut out
// a contiguous run containing it — one run per list, until enough lists have
// been cut.
//
// Why this beats random/related removal on routing problems: taking a
// contiguous run leaves a genuine hole in a route rather than punching
// isolated gaps, so the recreate can re-thread whole segments and the routes
// gain the slack that lets a different assignment win. Removing the same
// number of scattered elements usually just puts them straight back.
//
// sequence shape only — a "string" is a run of consecutive positions, which has no
// meaning for assignment variables. Requires nearby lists (a configured
// search.nearby.distance); without either it delegates to the random ruin.
template <typename Solution>
class SisrRuin final : public RuinOperator<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    // max_string_removals — how many distinct lists may be cut in one kick.
    // max_string_size     — upper bound on one run's length (also capped by the
    //                     average length of the routes in use, as in the paper).
    SisrRuin(int max_string_removals, int max_string_size)
        : max_string_removals_(std::max(1, max_string_removals)),
          max_string_size_(std::max(1, max_string_size)) {}

    const char* name() const override { return "sisrRuin"; }

    std::vector<int> select_ruin_set(OperatorContext<Solution>& ctx, int ruin_count,
                                     std::mt19937_64& rng) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            return fallback_.select_ruin_set(ctx, ruin_count, rng);
        } else {
            const Solution& solution = ctx.editor.solution();
            const int list_count = Traits::list_count(solution);
            const int element_count = Traits::element_count(solution);
            if (!ctx.nearby.enabled() || list_count == 0 || element_count == 0) {
                return fallback_.select_ruin_set(ctx, ruin_count, rng);
            }

            // The paper's cardinality rule: a string never exceeds the average
            // length of the routes in use, so the kick stays proportional to the
            // instance. Empty lists are left out: a fleet with many idle vehicles
            // would otherwise cap every string at a visit or two.
            const auto [assigned_total, used_lists] = lists_in_use(solution);
            const int average_list_size = used_lists > 0 ? assigned_total / used_lists : 0;
            const int max_string_size = std::max(1, std::min(max_string_size_, average_list_size));
            // No more lists can be cut than hold visits (an empty one is never
            // cut): stopping there only ends the walk over the neighbours early.
            const int max_string_removals = std::min(std::max(1, used_lists), max_string_removals_);

            std::vector<int> ruined =
                    cut_strings(ctx, ruin_count, max_string_removals, max_string_size, rng);
            // Nothing cuttable (e.g. every neighbour unassigned): rather than
            // hand back an empty kick, let the random ruin produce one.
            if (ruined.empty()) return fallback_.select_ruin_set(ctx, ruin_count, rng);
            return ruined;
        }
    }

    // The paper's own size rule, for a caller that asks for `mean_count`
    // elements on average (RuinOperator::select_ruin_set_of_mean): the longest
    // string L is max_string_size, kept to the average length of the lists in
    // use, and the number of strings is drawn uniformly from
    // [1, 4 * mean_count / (1 + L)), still at most max_string_removals. No
    // count caps the strings then, apart from n - 1 in all (mean_count is
    // first kept to the number of elements). Without nearby lists, or with nothing
    // assigned, or when nothing could be cut, it falls back to the default
    // rule (a count around the mean, through select_ruin_set).
    std::vector<int> select_ruin_set_of_mean(OperatorContext<Solution>& ctx, double mean_count,
                                             std::mt19937_64& rng) override {
        if constexpr (Traits::shape != Shape::Sequence) {
            return RuinOperator<Solution>::select_ruin_set_of_mean(ctx, mean_count, rng);
        } else {
            const Solution& solution = ctx.editor.solution();
            const int element_count = Traits::element_count(solution);
            const auto [assigned_total, used_lists] = lists_in_use(solution);
            if (!ctx.nearby.enabled() || element_count < 2 || used_lists == 0) {
                return RuinOperator<Solution>::select_ruin_set_of_mean(ctx, mean_count, rng);
            }
            // Kept to the elements first, so that the number of strings fits an int.
            // L is real-valued in the paper's formula; strings are cut at its floor.
            const double mean = std::clamp(mean_count, 1.0, static_cast<double>(element_count));
            const double longest =
                    std::min(static_cast<double>(max_string_size_),
                             static_cast<double>(assigned_total) / static_cast<double>(used_lists));
            const double most_strings = 4.0 * mean / (1.0 + longest) - 1.0;
            const int strings = static_cast<int>(
                    std::floor(random_real(rng, 1.0, std::max(1.0, most_strings) + 1.0)));
            const int max_string_removals = std::min({used_lists, strings, max_string_removals_});
            // No count caps the strings, apart from at most n - 1 of the n
            // elements (unassigned ones counted), as everywhere else
            // (ruin/count.hpp).
            std::vector<int> ruined =
                    cut_strings(ctx, element_count - 1, std::max(1, max_string_removals),
                                std::max(1, static_cast<int>(longest)), rng);
            if (ruined.empty()) {
                return RuinOperator<Solution>::select_ruin_set_of_mean(ctx, mean_count, rng);
            }
            return ruined;
        }
    }

private:
    // {elements in lists, lists holding at least one}.
    static std::pair<int, int> lists_in_use(const Solution& solution) {
        int assigned_total = 0;
        int used_lists = 0;
        for (int l = 0; l < Traits::list_count(solution); ++l) {
            const int size = Traits::list_size(solution, l);
            assigned_total += size;
            if (size > 0) ++used_lists;
        }
        return {assigned_total, used_lists};
    }

    // Cuts up to `max_string_removals` strings of at most `max_string_size`
    // elements, `ruin_count` elements in all, around a random seed and outward
    // through its nearest neighbours. Empty when nothing could be cut.
    std::vector<int> cut_strings(OperatorContext<Solution>& ctx, int ruin_count,
                                 int max_string_removals, int max_string_size,
                                 std::mt19937_64& rng) {
        const Solution& solution = ctx.editor.solution();
        const int list_count = Traits::list_count(solution);
        const int element_count = Traits::element_count(solution);
        std::vector<char> list_cut(static_cast<std::size_t>(list_count), 0);
        std::vector<int> ruined;
        // At most one string per list cut: reserve no more than that.
        ruined.reserve(static_cast<std::size_t>(std::min<std::int64_t>(
                ruin_count, static_cast<std::int64_t>(max_string_removals) * max_string_size)));
        int cut_lists = 0;

        const int seed = random_index(rng, element_count);
        // The seed itself first, then outward through its neighbours: each
        // contributes the run around it in its own (not yet cut) list.
        if (!cut_string_around(ctx, seed, list_cut, ruined, max_string_size, ruin_count, rng)) {
            ++cut_lists;
        }
        for (int neighbor : ctx.nearby.of(seed)) {
            if (cut_lists >= max_string_removals) break;
            if (static_cast<int>(ruined.size()) >= ruin_count) break;
            if (!cut_string_around(ctx, neighbor, list_cut, ruined, max_string_size, ruin_count,
                                   rng)) {
                ++cut_lists;
            }
        }
        return ruined;
    }

    // Cuts the run containing `element` out of its list, appending the removed
    // ids to `ruined`. Returns true when nothing was cut (element unassigned,
    // or its list already cut) so the caller does not count a list removal.
    bool cut_string_around(OperatorContext<Solution>& ctx, int element, std::vector<char>& list_cut,
                           std::vector<int>& ruined, int max_string_size, int ruin_count,
                           std::mt19937_64& rng) {
        const Solution& solution = ctx.editor.solution();
        const int list = ctx.element_list[element];
        if (list < 0) return true;  // currently unassigned
        if (list_cut[static_cast<std::size_t>(list)]) return true;

        const int list_size = Traits::list_size(solution, list);
        if (list_size == 0) return true;

        // Run length in [1, min(list_size, max_string_size)], positioned so that
        // `element` falls somewhere inside it (the paper's random offset).
        const int upper = std::min(list_size, max_string_size);
        const int size = 1 + random_index(rng, upper);
        const int offset = random_index(rng, size);
        int start = ctx.element_position[element] - offset;

        for (int k = 0; k < size; ++k) {
            if (static_cast<int>(ruined.size()) >= ruin_count) break;
            // Wrap like a cyclic route: a run that passes the list's end goes on
            // from its start.
            int position = (start + k) % list_size;
            if (position < 0) position += list_size;
            ruined.push_back(Traits::element_at(solution, list, position));
        }
        list_cut[static_cast<std::size_t>(list)] = 1;
        return false;
    }

    int max_string_removals_;
    int max_string_size_;
    RandomRuin<Solution> fallback_;
};

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_STRATEGIES_RUIN_RECREATE_RUIN_SISR_HPP
