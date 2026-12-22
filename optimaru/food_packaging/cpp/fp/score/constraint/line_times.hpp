#ifndef FP_SCORE_CONSTRAINT_LINE_TIMES_HPP
#define FP_SCORE_CONSTRAINT_LINE_TIMES_HPP

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/global_constraint.hpp"
#include "optimaru/score/constraint/preview_pieces.hpp"
#include "optimaru/score/constraint/unit_constraint.hpp"

namespace fp {

namespace detail {

inline void requirePrepared(const PackagingSchedule& schedule) {
    if (schedule.pinnedPrefixLen.size() != static_cast<std::size_t>(schedule.listCountWithPool())) {
        throw std::logic_error(
                "fp constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

// Is this list the unassigned pool rather than a real packaging line?
inline bool isPool(const PackagingSchedule& schedule, int unit) {
    return unit >= schedule.lineCount();
}

// The non-empty cleaning windows [startCleaning, startProduction) of one
// line, in production order.
using CleaningWindows = std::vector<std::pair<Minutes, Minutes>>;

// The overlapping minutes summed over every pair of windows of two lines.
// Both lists must be one line's windows: sequential, so their starts and ends
// never decrease, and a sliding lower bound over `b` stays correct only
// because `a` is sorted too.
inline std::int64_t windowOverlap(const CleaningWindows& a, const CleaningWindows& b) {
    std::int64_t total = 0;
    std::size_t lo = 0;
    for (const auto& [aStart, aEnd] : a) {
        while (lo < b.size() && b[lo].second <= aStart) ++lo;
        for (std::size_t i = lo; i < b.size() && b[i].first < aEnd; ++i) {
            const Minutes start = std::max(aStart, b[i].first);
            const Minutes end = std::min(aEnd, b[i].second);
            if (start < end) total += end - start;
        }
    }
    return total;
}

// ---------------------------------------------------------------------------
// LineTimes -- one walk of a line's jobs for every component
// ---------------------------------------------------------------------------
// All five components read the job times of the lines: the lateness past the
// two deadlines, the time the line is busy, its cleaning windows and the
// minutes it produces. They share this context, which derives them in one
// walk along a line:
//   - a changed list is marked (on_list_changed) and walked again when a
//     component first reads it;
//   - a move preview (the sequence shape's piecewise contract) walks each
//     candidate line once per preview (SharedConstraintContext::
//     preview_pass), from the first job that is not where it was: the state
//     after every job of the current line is kept.
// The times are walkChain()'s (common.hpp); the pinned jobs at the head of a
// line, which the engine does not see, are part of the walk.
struct LineTimes final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "fp.line-times.v1";

    // A line after some of its jobs.
    struct State {
        Minutes end = 0;  // of the last job; the line's start when it has none
        int product = -1;
        int windowCount = 0;
        std::int64_t pastMaxEnd = 0;
        std::int64_t pastIdealEnd = 0;
        std::int64_t minutes = 0;  // produced, cleaning left out
    };
    struct Times {
        State state;
        CleaningWindows windows;
    };

    void prepare(const PackagingSchedule& schedule) {
        requirePrepared(schedule);
        if (!claimReset()) return;
        schedule_ = &schedule;
        const int lineCount = schedule.lineCount();
        facts_.clear();
        for (const Job& job : schedule.jobs) {
            facts_.push_back(
                    {job.durationMinutes, job.maxEndTime, job.idealEndTime, job.productIndex});
        }
        lines_.resize(static_cast<std::size_t>(lineCount));
        for (LineState& line : lines_) line.stale = true;
        sameOperator_.assign(static_cast<std::size_t>(lineCount), {});
        for (int l = 0; l < lineCount; ++l) {
            for (int m = 0; m < lineCount; ++m) {
                if (m != l && schedule.lines[m].operator_index == schedule.lines[l].operator_index)
                    sameOperator_[l].push_back(m);
            }
        }
        for (Slot& slot : slots_) slot.pass = 0;
    }

    void on_list_changed(int list) override {
        if (list < static_cast<int>(lines_.size())) lines_[list].stale = true;
    }

    // The other lines served by the same operator (lines with no operator
    // count as sharing one).
    const std::vector<int>& sameOperator(int line) const { return sameOperator_[line]; }

    // `line` as it is now.
    const Times& current(int line) const { return refreshed(line).times; }

    // `line` holding `members` (engine element ids, behind the pinned jobs):
    // the kept walk when that is what it holds now.
    const Times& holding(int line, const std::vector<int>& members) const {
        const LineState& now = refreshed(line);
        if (now.members == members) return now.times;
        startAfterPinned(line, now, scratch_.times);
        Walker walker{*this, scratch_.times};
        for (const int element : members) walker.step(schedule_->engineToJob[element]);
        return scratch_.times;
    }

    // `line` holding the pieces of a previewed move. Within a preview pass the
    // answers for two lines are kept; outside one the next call overwrites it.
    const Times& candidate(int line, const optimaru::ListPiece* pieces, int count) const {
        Slot* slot = &scratch_;
        if (preview_pass != 0) {
            for (Slot& kept : slots_) {
                if (kept.pass == preview_pass && kept.line == line) return kept.times;
            }
            for (Slot& kept : slots_) {
                if (kept.pass != preview_pass) {
                    slot = &kept;
                    break;
                }
            }
            slot->pass = preview_pass;
            slot->line = line;
        }
        const LineState& now = refreshed(line);
        int p = 0;
        if (count > 0 && pieces[0].list == line && pieces[0].begin == 0 && !pieces[0].reversed) {
            startAfter(now, schedule_->pinnedPrefixLen[line] + pieces[0].end, slot->times);
            p = 1;
        } else {
            startAfterPinned(line, now, slot->times);
        }
        Walker walker{*this, slot->times};
        for (; p < count; ++p) {
            const optimaru::ListPiece& piece = pieces[p];
            if (piece.detached()) {
                walker.step(schedule_->engineToJob[piece.begin]);
                continue;
            }
            const int* jobs =
                    schedule_->rawList(piece.list).data() + schedule_->pinnedPrefixLen[piece.list];
            if (piece.reversed) {
                for (int i = piece.end - 1; i >= piece.begin; --i) walker.step(jobs[i]);
            } else {
                for (int i = piece.begin; i < piece.end; ++i) walker.step(jobs[i]);
            }
        }
        return slot->times;
    }

private:
    // What the walk reads of a job.
    struct JobFacts {
        Minutes duration;
        Minutes maxEnd;
        Minutes idealEnd;
        int product;
    };
    struct LineState {
        bool stale = true;
        std::vector<int> members;  // the engine's view: element ids, no pinned job
        std::vector<State> after;  // [k]: the line after its first k jobs
        Times times;               // after all of them
    };
    struct Walker {
        const LineTimes& context;
        Times& times;

        void step(int jobIndex) {
            const JobFacts& job = context.facts_[jobIndex];
            State& state = times.state;
            if (state.product >= 0) {
                // A pair with no cleanup entry throws, as in the full recompute.
                const Minutes start = state.end;
                state.end += ScoreCalculator::cleanupOrThrow(*context.schedule_, state.product,
                                                             job.product);
                if (start < state.end) {
                    times.windows.emplace_back(start, state.end);
                    ++state.windowCount;
                }
            }
            state.end += job.duration;
            state.product = job.product;
            state.minutes += job.duration;
            state.pastMaxEnd += std::max<Minutes>(0, state.end - job.maxEnd);
            state.pastIdealEnd += std::max<Minutes>(0, state.end - job.idealEnd);
        }
    };
    struct Slot {
        std::uint64_t pass = 0;
        int line = -1;
        Times times;
    };

    const LineState& refreshed(int line) const {
        LineState& state = lines_[line];
        if (!state.stale) return state;
        const std::vector<int>& jobs = schedule_->rawList(line);
        const std::size_t pinned = static_cast<std::size_t>(schedule_->pinnedPrefixLen[line]);
        state.times.state = State{};
        state.times.state.end = schedule_->lines[line].startDateTime;
        state.times.windows.clear();
        state.after.clear();
        state.after.push_back(state.times.state);
        state.members.clear();
        Walker walker{*this, state.times};
        for (std::size_t i = 0; i < jobs.size(); ++i) {
            walker.step(jobs[i]);
            state.after.push_back(state.times.state);
            if (i >= pinned) state.members.push_back(schedule_->jobToEngine[jobs[i]]);
        }
        state.stale = false;
        return state;
    }

    static void startAfter(const LineState& now, int jobs, Times& out) {
        out.state = now.after[static_cast<std::size_t>(jobs)];
        out.windows.assign(now.times.windows.begin(),
                           now.times.windows.begin() + out.state.windowCount);
    }
    void startAfterPinned(int line, const LineState& now, Times& out) const {
        startAfter(now, schedule_->pinnedPrefixLen[line], out);
    }

    const PackagingSchedule* schedule_ = nullptr;
    std::vector<JobFacts> facts_;  // per job
    std::vector<std::vector<int>> sameOperator_;
    mutable std::vector<LineState> lines_;
    // A preview prices at most two lists; a third, or a call outside a
    // preview, is walked into the scratch slot and kept no longer.
    mutable Slot slots_[2];
    mutable Slot scratch_;
};

}  // namespace detail

}  // namespace fp

#endif  // FP_SCORE_CONSTRAINT_LINE_TIMES_HPP
