// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_RUN_ROWS_HPP
#define OPTIMARU_SCORE_CONSTRAINT_RUN_ROWS_HPP

#include <cassert>
#include <cstddef>
#include <vector>

namespace optimaru {

// Rows of positions in order (a team's round indexes, an employee's days, a
// teacher's periods), each position holding a count of members. A position
// is occupied while its count is above 0, and a maximal stretch of occupied
// positions is a run. A constraint that charges each run by its length
// ("home games on 4 or more rounds in a row", "at most 5 working days in a
// row") keeps its total from change(), which moves one count and returns how
// the summed run cost changed.
//
// Only an occupancy flip moves a run: a position turning occupied merges the
// runs to its left and right with it, one turning empty splits its run in
// two. change() prices the run through the position before and after, so a
// call costs the length of that run, not of the row, and a count that stays
// above 0 costs nothing. Counts are kept per position, so the joins and
// leaves of one move may arrive in either order.
//
// `cost(start, length)` prices one run of `length` positions beginning at
// `start` (length >= 1). Passing the start lets a rule treat a run that
// touches the first or last position differently. The empty run costs 0.
// Rows and positions are dense indexes, unchecked.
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

    // Adds `delta` to the count at (row, position) without pricing anything:
    // for filling the rows before pricing them with rowCost().
    void add(int row, int position, int delta) {
        int& slot = counts_[at(row, position)];
        slot += delta;
        assert(slot >= 0 && "RunRows: more leaves than joins at a position");
    }

    // Adds `delta` to the count at (row, position) and returns the change in
    // the summed cost of the row's runs.
    template <typename RunCost>
    auto change(int row, int position, int delta, const RunCost& cost) -> decltype(cost(0, 1)) {
        using Cost = decltype(cost(0, 1));
        const std::size_t base = at(row, 0);
        int& slot = counts_[base + static_cast<std::size_t>(position)];
        const bool wasOccupied = slot > 0;
        slot += delta;
        assert(slot >= 0 && "RunRows: more leaves than joins at a position");
        const bool isOccupied = slot > 0;
        if (wasOccupied == isOccupied) return Cost{};
        const Cost gain = filled(base, position, /*emptied=*/-1, cost);
        return isOccupied ? gain : -gain;
    }

    // What change(row, from, -1) and change(row, to, 1) would return together,
    // with nothing changed: one member of the row moves from position `from`
    // to `to`. Either may be -1: the member only joins, or only leaves.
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
    auto rowCost(int row, const RunCost& cost) const -> decltype(cost(0, 1)) {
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
    // The summed run cost with `position` occupied less the cost with it empty,
    // whatever its count, in the row that starts at `base`. `emptied` is a
    // position taken as empty (-1 = none).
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
