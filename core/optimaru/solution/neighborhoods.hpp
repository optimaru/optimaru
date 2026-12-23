// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_NEIGHBORHOODS_HPP
#define OPTIMARU_SOLUTION_NEIGHBORHOODS_HPP

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace optimaru {

// ---------------------------------------------------------------------------
// Neighborhoods
// ---------------------------------------------------------------------------
// Precomputed k-nearest-neighbor lists for nearby selection (a
// domain-provided distance or position). Built once at solve start from
// Settings::selection.nearby; used to bias move selection toward pairs
// that are close to each other (a distant relocate/swap is almost never an
// improvement on spatial problems) and to drive the LNS related-ruin operator.
class Neighborhoods {
public:
    void build(int n, int k, const std::function<double(int, int)>& meter) {
        neighbors_.assign(n, {});
        if (n < 2) return;
        std::vector<std::pair<double, int>> by_distance;
        for (int i = 0; i < n; ++i) {
            by_distance.clear();
            for (int j = 0; j < n; ++j) {
                if (j != i) by_distance.emplace_back(meter(i, j), j);
            }
            int keep = std::min<int>(k, static_cast<int>(by_distance.size()));
            std::partial_sort(by_distance.begin(), by_distance.begin() + keep, by_distance.end());
            neighbors_[i].reserve(keep);
            for (int p = 0; p < keep; ++p) neighbors_[i].push_back(by_distance[p].second);
        }
    }

    // The lists build() makes for the distance |position(i) - position(j)| (positions finite),
    // without comparing every pair: O(n log n + n k) with few entities at one distance, where
    // build() takes O(n^2) always.
    void build_on_line(int n, int k, const std::function<double(int)>& position) {
        neighbors_.assign(n, {});
        if (n < 2) return;
        std::vector<std::pair<double, int>> line;
        line.reserve(n);
        for (int i = 0; i < n; ++i) line.emplace_back(position(i), i);
        std::sort(line.begin(), line.end());
        const std::size_t keep = static_cast<std::size_t>(std::clamp(k, 0, n - 1));
        std::vector<int> tied;
        for (std::size_t at = 0; at < line.size(); ++at) {
            std::vector<int>& near = neighbors_[line[at].second];
            near.reserve(keep);
            std::size_t left = at, right = at + 1;  // taken: [left, right)
            while (near.size() < keep) {
                const double before = left > 0 ? line[at].first - line[left - 1].first : 0.0;
                const double after = right < line.size() ? line[right].first - line[at].first : 0.0;
                const double distance = left == 0              ? after
                                        : right == line.size() ? before
                                                               : std::min(before, after);
                // Equal distances go by index, as in build().
                tied.clear();
                while (left > 0 && line[at].first - line[left - 1].first == distance)
                    tied.push_back(line[--left].second);
                while (right < line.size() && line[right].first - line[at].first == distance)
                    tied.push_back(line[right++].second);
                std::sort(tied.begin(), tied.end());
                for (std::size_t t = 0; t < tied.size() && near.size() < keep; ++t)
                    near.push_back(tied[t]);
            }
        }
    }

    bool enabled() const { return !neighbors_.empty(); }
    const std::vector<int>& of(int i) const { return neighbors_[i]; }

private:
    std::vector<std::vector<int>> neighbors_;  // ascending by distance
};

}  // namespace optimaru

#endif  // OPTIMARU_SOLUTION_NEIGHBORHOODS_HPP
