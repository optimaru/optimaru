#ifndef FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP
#define FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP

#include <algorithm>
#include <cstdint>
#include <vector>

#include "fp/score/constraint/common.hpp"

namespace fp {

// Hard, weight 1: operatorCleaningConflictCost — the minutes two cleaning
// windows overlap on lines that share one operator. A person cannot clean two
// machines at once. Raw cost (one global total) = the summed overlap, in
// minutes, of the cleaning windows [startCleaning, startProduction) over every
// unordered pair of assigned jobs whose lines share an operator, so 0 = no
// operator has two cleanings at once. The exponent shapes that total.
//
// Global because the pairs span units: the conflicting jobs sit on DIFFERENT
// lines (two jobs on the same line share its operator too, but their windows
// are strictly sequential, so they can never overlap).
//
// The cleaning windows of a line depend on that line's chain alone and come
// from its shared walk (detail::LineTimes). The component keeps the overlap
// of every pair of lines sharing an operator. A notified line is marked;
// cost() re-prices only the marked lines' pairs, two pointers over two
// sorted window lists (detail::windowOverlap), and a move preview prices the
// candidate lines' pairs the same way. A move costs the touched lines'
// lengths and their same-operator partners, not a scan over every pair of
// jobs. Lines that share no operator cost nothing (costs_nothing): the
// operators do not change between two resets.
struct OperatorCleaningConflictCost final : detail::LineTimesGlobal {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit OperatorCleaningConflictCost(double weight = kDefaultWeight)
        : detail::LineTimesGlobal("operatorCleaningConflictCost", weight, kDefaultLevel) {}

    void reset(const PackagingSchedule& schedule,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        times_->prepare(schedule);
        lineCount_ = schedule.lineCount();
        pairs_.assign(static_cast<std::size_t>(lineCount_) * lineCount_, 0);
        marked_.assign(static_cast<std::size_t>(lineCount_), 0);
        markedLines_.clear();
        total_ = 0;
        for (int line = 0; line < lineCount_; ++line) mark(line);
        noneShared_ = markedLines_.empty();
    }
    void on_unit_changed(const PackagingSchedule& /*schedule*/, int unit,
                         const std::vector<int>& /*members*/) override {
        if (unit < lineCount_) mark(unit);  // the pool has no windows
    }
    double cost() const override {
        for (const int line : markedLines_) {
            const detail::CleaningWindows& windows = times_->current(line).windows;
            for (const int other : times_->sameOperator(line)) {
                if (marked_[other] && other < line) continue;  // each marked pair once
                const std::int64_t overlap =
                        detail::windowOverlap(windows, times_->current(other).windows);
                total_ += overlap - pair(line, other);
                pair(line, other) = pair(other, line) = overlap;
            }
        }
        for (const int line : markedLines_) marked_[line] = 0;
        markedLines_.clear();
        return static_cast<double>(total_);
    }
    bool costs_nothing() const override { return noneShared_; }

    // A move preview: the pairs of the candidate lines re-priced on their
    // candidate windows, the pair of two candidate lines once.
    bool supports_preview() const override { return true; }
    double preview_cost(const PackagingSchedule& schedule, const optimaru::PreviewedUnit* changes,
                        int count) const override {
        // holding() keeps one walk, so the windows are copied out of it.
        if (candidates_.size() < static_cast<std::size_t>(count)) candidates_.resize(count);
        for (int i = 0; i < count; ++i) {
            const int line = changes[i].unit;
            if (detail::isPool(schedule, line) || times_->sameOperator(line).empty()) continue;
            candidates_[i] = times_->holding(line, *changes[i].members).windows;
        }
        return with(schedule, changes, count,
                    [&](const optimaru::PreviewedUnit& change) -> const detail::CleaningWindows& {
                        return candidates_[&change - changes];
                    });
    }
    bool supports_piecewise_preview() const override { return true; }
    bool piecewise_preview_cost(const PackagingSchedule& schedule,
                                const optimaru::PreviewedUnit* changes, int count,
                                double& out) const override {
        // LineTimes keeps two candidate lines, and those only within a pass.
        if (count > 2 || (count == 2 && times_->preview_pass == 0)) return false;
        out = with(schedule, changes, count,
                   [&](const optimaru::PreviewedUnit& change) -> const detail::CleaningWindows& {
                       return times_->candidate(change.unit, change.pieces, change.piece_count)
                               .windows;
                   });
        return true;
    }

private:
    void mark(int line) {
        if (marked_[line] || times_->sameOperator(line).empty()) return;
        marked_[line] = 1;
        markedLines_.push_back(line);
    }
    std::int64_t& pair(int line, int other) const {
        return pairs_[static_cast<std::size_t>(line) * lineCount_ + other];
    }
    template <typename WindowsOf>
    double with(const PackagingSchedule& schedule, const optimaru::PreviewedUnit* changes,
                int count, WindowsOf&& windowsOf) const {
        cost();  // the pairs as they are now
        std::int64_t total = total_;
        for (int i = 0; i < count; ++i) {
            const int line = changes[i].unit;
            if (detail::isPool(schedule, line) || times_->sameOperator(line).empty()) continue;
            const detail::CleaningWindows& windows = windowsOf(changes[i]);
            for (const int other : times_->sameOperator(line)) {
                const auto* const end = changes + count;
                const auto* const moved = std::find_if(
                        changes, end, [&](const auto& change) { return change.unit == other; });
                if (moved != end && moved < changes + i) continue;
                total += (moved != end ? detail::windowOverlap(windows, windowsOf(*moved))
                                       : detail::windowOverlap(windows,
                                                               times_->current(other).windows)) -
                         pair(line, other);
            }
        }
        return static_cast<double>(total);
    }

    int lineCount_ = 0;
    bool noneShared_ = false;
    mutable std::vector<std::int64_t> pairs_;  // line x line overlap, symmetric
    mutable std::vector<char> marked_;         // per line: its pairs are out of date
    mutable std::vector<int> markedLines_;
    mutable std::int64_t total_ = 0;
    mutable std::vector<detail::CleaningWindows> candidates_;  // scratch, per changed line
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP
