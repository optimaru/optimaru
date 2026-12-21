#ifndef FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP
#define FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP

#include <cstdint>
#include <numeric>
#include <utility>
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
// The cleaning windows of a line depend on that line's chain alone, so the
// component keeps each line's windows and, per pair of lines sharing an
// operator, their overlap. A notified line is marked; cost() re-derives the
// marked lines' windows and re-prices only their pairs, two pointers over
// two sorted window lists (detail::windowOverlap, which the monolithic
// calculator uses too). A move costs the touched lines' lengths and their
// same-operator partners, not a scan over every pair of jobs.
struct OperatorCleaningConflictCost final : FpGlobalConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit OperatorCleaningConflictCost(double weight = kDefaultWeight)
        : FpGlobalConstraint("operatorCleaningConflictCost", weight, kDefaultLevel) {}

    void reset(const PackagingSchedule& schedule,
               const std::vector<std::vector<int>>& /*members_per_unit*/) override {
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        const int lineCount = schedule.lineCount();
        sameOperator_ = detail::sameOperatorLines(schedule);
        windows_.resize(lineCount);
        pairs_.assign(static_cast<std::size_t>(lineCount) * lineCount, 0);
        marked_.assign(lineCount, 1);
        markedLines_.resize(lineCount);
        std::iota(markedLines_.begin(), markedLines_.end(), 0);
        total_ = 0;
    }
    void on_unit_changed(const PackagingSchedule& schedule, int unit,
                         const std::vector<int>& /*members*/) override {
        schedule_ = &schedule;
        if (unit >= schedule.lineCount() || marked_[unit]) return;  // the pool has no windows
        marked_[unit] = 1;
        markedLines_.push_back(unit);
    }
    double cost() const override {
        if (markedLines_.empty()) return static_cast<double>(total_);
        const PackagingSchedule& schedule = *schedule_;
        const std::size_t lineCount = static_cast<std::size_t>(schedule.lineCount());
        for (int line : markedLines_) detail::cleaningWindows(schedule, line, windows_[line]);
        for (int line : markedLines_) {
            for (int other : sameOperator_[line]) {
                if (marked_[other] && other < line) continue;  // each marked pair once
                std::int64_t& pair = pairs_[static_cast<std::size_t>(line) * lineCount + other];
                total_ -= pair;
                pair = detail::windowOverlap(windows_[line], windows_[other]);
                pairs_[static_cast<std::size_t>(other) * lineCount + line] = pair;
                total_ += pair;
            }
        }
        for (int line : markedLines_) marked_[line] = 0;
        markedLines_.clear();
        return static_cast<double>(total_);
    }

private:
    const PackagingSchedule* schedule_ = nullptr;
    std::vector<std::vector<int>> sameOperator_;                             // per line
    mutable std::vector<std::vector<std::pair<Minutes, Minutes>>> windows_;  // per line
    mutable std::vector<std::int64_t> pairs_;  // line x line overlap, symmetric
    mutable std::vector<char> marked_;         // per line: windows out of date
    mutable std::vector<int> markedLines_;
    mutable std::int64_t total_ = 0;
};

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_OPERATOR_CLEANING_CONFLICT_COST_HPP
