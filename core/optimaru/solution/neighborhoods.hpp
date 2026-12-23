// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLUTION_NEIGHBORHOODS_HPP
#define OPTIMARU_SOLUTION_NEIGHBORHOODS_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <stdexcept>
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

    // The lists build() makes for the distance |position(i) - position(j)|, without comparing every
    // pair: O(n log n + n k log k) where build() takes O(n^2). Throws on a position that is not
    // finite.
    void build_on_line(int n, int k, const std::function<double(int)>& position) {
        neighbors_.assign(n, {});
        if (n < 2) return;
        std::vector<std::pair<double, int>> line;
        line.reserve(n);
        for (int i = 0; i < n; ++i) {
            line.emplace_back(position(i), i);
            if (!std::isfinite(line.back().first))
                throw std::invalid_argument("nearby position must be finite");
        }
        std::sort(line.begin(), line.end());
        // The run of equal positions each place of the line is in: [first, last).
        const std::size_t size = line.size();
        std::vector<std::size_t> first(size, 0), last(size, size);
        for (std::size_t at = 1; at < size; ++at)
            first[at] = line[at].first == line[at - 1].first ? first[at - 1] : at;
        for (std::size_t at = size - 1; at-- > 0;)
            last[at] = line[at].first == line[at + 1].first ? last[at + 1] : at + 1;

        const std::size_t keep = static_cast<std::size_t>(std::clamp(k, 0, n - 1));
        std::vector<int> tied;
        // A run is sorted by index, so its first `keep` entries are all a list can need of it.
        const auto take = [&](std::size_t run, std::size_t self) {
            const std::size_t end = std::min(last[run], first[run] + keep + 1);
            for (std::size_t t = first[run]; t < end; ++t)
                if (t != self) tied.push_back(line[t].second);
        };
        for (std::size_t at = 0; at < size; ++at) {
            std::vector<int>& near = neighbors_[line[at].second];
            near.reserve(keep);
            const auto append = [&] {
                // Equal distances go by index, as in build().
                std::sort(tied.begin(), tied.end());
                for (std::size_t t = 0; t < tied.size() && near.size() < keep; ++t)
                    near.push_back(tied[t]);
                tied.clear();
            };
            const auto before = [&](std::size_t left) {
                return line[at].first - line[left - 1].first;
            };
            const auto after = [&](std::size_t right) {
                return line[right].first - line[at].first;
            };
            take(at, at);
            append();
            std::size_t left = first[at], right = last[at];  // taken: [left, right)
            while (near.size() < keep) {
                const double distance = left == 0       ? after(right)
                                        : right == size ? before(left)
                                                        : std::min(before(left), after(right));
                for (; left > 0 && before(left) == distance; left = first[left - 1])
                    take(left - 1, at);
                for (; right < size && after(right) == distance; right = last[right])
                    take(right, at);
                append();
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
