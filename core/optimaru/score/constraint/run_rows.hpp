// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_RUN_ROWS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_RUN_ROWS_HPP

#include <cassert>
#include <cstddef>
#include <vector>

namespace optimaru {

// Rows of positions in order (an employee's days, a team's rounds), each with a count of members. A
// position is occupied while its count is above 0; a maximal stretch of occupied positions is a
// run. For constraints that charge each run by its length ("at most 5 working days in a row"):
// change() moves one count and returns how the summed run cost changed.
//
// A call costs the length of the run it touches, and nothing while a count stays above 0. The joins
// and leaves of one move may come in either order.
//
// `cost(start, length)` prices one run beginning at `start` (length >= 1). Rows and positions are
// dense indexes, unchecked.
class RunRows {
public:
    // `rows` x `positions`, every count 0.
    void reset(int rows, int positions) {
        rows_ = rows < 0 ? 0 : rows;
        positions_ = positions < 0 ? 0 : positions;
        counts_.assign(static_cast<std::size_t>(rows_) * static_cast<std::size_t>(positions_), 0);
    }

    int rows() const { return rows_; }
    int positions() const { return positions_; }
    int count(int row, int position) const { return counts_[at(row, position)]; }

    // Adds `delta` to a count without pricing: for filling the rows before row_cost().
    void add(int row, int position, int delta) {
        int& slot = counts_[at(row, position)];
        slot += delta;
        assert(slot >= 0 && "RunRows: more leaves than joins at a position");
    }

    // Adds `delta` to a count and returns the change in the row's summed run cost.
    template <typename RunCost>
    auto change(int row, int position, int delta, const RunCost& cost) -> decltype(cost(0, 1)) {
        using Cost = decltype(cost(0, 1));
        const std::size_t base = at(row, 0);
        int& slot = counts_[base + static_cast<std::size_t>(position)];
        const bool was_occupied = slot > 0;
        slot += delta;
        assert(slot >= 0 && "RunRows: more leaves than joins at a position");
        const bool is_occupied = slot > 0;
        if (was_occupied == is_occupied) return Cost{};
        const Cost gain = filled(base, position, /*emptied=*/-1, cost);
        return is_occupied ? gain : -gain;
    }

    // What change(row, from, -1) and change(row, to, 1) would return together, with nothing
    // changed. Either position may be -1.
    template <typename RunCost>
    auto preview_move(int row, int from, int to, const RunCost& cost) const
            -> decltype(cost(0, 1)) {
        decltype(cost(0, 1)) total{};
        if (from == to) return total;
        const std::size_t base = at(row, 0);
        const bool empties = from >= 0 && counts_[base + static_cast<std::size_t>(from)] == 1;
        if (empties) total -= filled(base, from, /*emptied=*/-1, cost);
        if (to >= 0 && counts_[base + static_cast<std::size_t>(to)] == 0) {
            total += filled(base, to, empties ? from : -1, cost);
        }
        return total;
    }

    // The summed cost of one row's runs, from scratch.
    template <typename RunCost>
    auto row_cost(int row, const RunCost& cost) const -> decltype(cost(0, 1)) {
        using Cost = decltype(cost(0, 1));
        const std::size_t base = at(row, 0);
        Cost total{};
        int length = 0;
        for (int position = 0; position < positions_; ++position) {
            if (counts_[base + static_cast<std::size_t>(position)] > 0) {
                ++length;
            } else if (length > 0) {
                total += cost(position - length, length);
                length = 0;
            }
        }
        if (length > 0) total += cost(positions_ - length, length);
        return total;
    }

private:
    // The row's run cost with `position` occupied less that with it empty, whatever its count. The
    // row starts at `base`; `emptied` is a position taken as empty (-1 = none).
    template <typename RunCost>
    auto filled(std::size_t base, int position, int emptied, const RunCost& cost) const
            -> decltype(cost(0, 1)) {
        const auto occupied = [&](int p) {
            return p != emptied && counts_[base + static_cast<std::size_t>(p)] > 0;
        };
        int first = position;
        while (first > 0 && occupied(first - 1)) --first;
        int last = position;
        while (last + 1 < positions_ && occupied(last + 1)) ++last;
        const int left = position - first;
        const int right = last - position;
        auto gain = cost(first, left + 1 + right);
        if (left > 0) gain -= cost(first, left);
        if (right > 0) gain -= cost(position + 1, right);
        return gain;
    }

    std::size_t at(int row, int position) const {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(positions_) +
               static_cast<std::size_t>(position);
    }

    int rows_ = 0;
    int positions_ = 0;
    std::vector<int> counts_;
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_RUN_ROWS_HPP
