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

// SISR ruin, Slack Induction by Substring Removal (Christiaens & Vanden Berghe, 2020; sequence
// shape only): from a seed element outward through its nearest neighbours, it cuts one run of
// consecutive elements out of each neighbour's list. A run leaves a real hole in a route, so the
// recreate can re-thread whole segments; scattered elements usually go straight back. Falls back to
// the random ruin without nearby lists.
template <typename Solution>
class SisrRuin final : public RuinOperator<Solution> {
    using Traits = SolutionTraits<Solution>;

public:
    // max_string_removals: how many lists may be cut in one kick. max_string_size: the longest run
    // (also capped by the average length of the routes in use).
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

            // The paper's rule: a string is no longer than the average route in use. Empty lists
            // are left out, or many idle vehicles would cap every string at a visit or two.
            const auto [assigned_total, used_lists] = lists_in_use(solution);
            const int average_list_size = used_lists > 0 ? assigned_total / used_lists : 0;
            const int max_string_size = std::max(1, std::min(max_string_size_, average_list_size));
            // An empty list is never cut, so stop the walk over the neighbours there.
            const int max_string_removals = std::min(std::max(1, used_lists), max_string_removals_);

            std::vector<int> ruined =
                    cut_strings(ctx, ruin_count, max_string_removals, max_string_size, rng);
            // Nothing to cut (every neighbour unassigned, say).
            if (ruined.empty()) return fallback_.select_ruin_set(ctx, ruin_count, rng);
            return ruined;
        }
    }

    // The paper's size rule for `mean_count` elements on average: the longest string L is
    // max_string_size, at most the average length of the lists in use, and the number of strings is
    // drawn uniformly from [1, 4 * mean_count / (1 + L)), at most max_string_removals. Falls back
    // to the default rule (select_ruin_set) when nothing can be cut.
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
            // Clamped first, so that the number of strings fits an int. L is real-valued in the
            // formula; strings are cut at its floor.
            const double mean = std::clamp(mean_count, 1.0, static_cast<double>(element_count));
            const double longest =
                    std::min(static_cast<double>(max_string_size_),
                             static_cast<double>(assigned_total) / static_cast<double>(used_lists));
            const double most_strings = 4.0 * mean / (1.0 + longest) - 1.0;
            const int strings = static_cast<int>(
                    std::floor(random_real(rng, 1.0, std::max(1.0, most_strings) + 1.0)));
            const int max_string_removals = std::min({used_lists, strings, max_string_removals_});
            // At most n - 1 of the n elements in all, as everywhere (ruin/count.hpp).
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

    // Cuts up to `max_string_removals` strings of at most `max_string_size` elements, `ruin_count`
    // in all, around a random seed and outward through its neighbours. Empty when nothing could be
    // cut.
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
        // The seed first, then its neighbours, each in its own list if that is not cut yet.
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

    // Cuts the run containing `element` out of its list and appends it to `ruined`. Returns true
    // when nothing was cut (element unassigned, or its list already cut).
    bool cut_string_around(OperatorContext<Solution>& ctx, int element, std::vector<char>& list_cut,
                           std::vector<int>& ruined, int max_string_size, int ruin_count,
                           std::mt19937_64& rng) {
        const Solution& solution = ctx.editor.solution();
        const int list = ctx.element_list[element];
        if (list < 0) return true;  // currently unassigned
        if (list_cut[static_cast<std::size_t>(list)]) return true;

        const int list_size = Traits::list_size(solution, list);
        if (list_size == 0) return true;

        // Run length in [1, min(list_size, max_string_size)], at a random offset around `element`.
        const int upper = std::min(list_size, max_string_size);
        const int size = 1 + random_index(rng, upper);
        const int offset = random_index(rng, size);
        int start = ctx.element_position[element] - offset;

        for (int k = 0; k < size; ++k) {
            if (static_cast<int>(ruined.size()) >= ruin_count) break;
            // A run that passes the list's end goes on from its start.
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
