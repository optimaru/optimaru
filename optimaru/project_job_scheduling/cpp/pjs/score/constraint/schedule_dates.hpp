#ifndef PJS_SCORE_CONSTRAINT_SCHEDULE_DATES_HPP
#define PJS_SCORE_CONSTRAINT_SCHEDULE_DATES_HPP

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <vector>

#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/utils/bits.hpp"
#include "pjs/model/domain.hpp"

namespace pjs {

namespace detail {

inline void requirePrepared(const ProjectJobSchedule& schedule) {
    if (!schedule.prepared) {
        throw std::logic_error(
                "pjs constraints require "
                "ScoreCalculator::prepare(schedule) first");
    }
}

}  // namespace detail

// ---------------------------------------------------------------------------
// The dates of the schedule, shared
// ---------------------------------------------------------------------------
// The derived dates of every allocation, and the four totals that hang on
// them, one per constraint: kept once for all the components of a calculator.
//
// A change is only written down when it is heard: the allocation is marked
// pending. The next read takes the pending allocations in topological order,
// recomputes each one's dates from its predecessors, and marks the successors
// when its end date moved, so an allocation is looked at once per read and the
// walk stops where nothing moves. The changes of one move, and the undoing of
// a rejected move together with the next one, are therefore one walk. A window
// that shifts gives back and takes only the days in which it differs.
//
// Unassigned allocations (modeDelay == -1) pass dates through with delay 0 and
// duration 0 and use no resource.
//
// Jobs, modes, capacities and precedences are read once per calculator reset:
// they do not change between two resets. An entity of this use case is an
// allocation, so on_member_changed() gets an allocation index.
class ScheduleDates final : public optimaru::ResetOnceContext {
public:
    static constexpr const char* kKey = "pjs.dates";

    // Once per calculator reset, whichever component resets first. Every
    // allocation starts as unassigned at day 0 and pending.
    void resetOnce(const ProjectJobSchedule& schedule) {
        if (!claimReset()) return;
        detail::requirePrepared(schedule);
        schedule_ = &schedule;
        readFacts();
        const std::size_t count = schedule.allocations.size();
        startDate_.assign(count, 0);
        endDate_.assign(count, 0);
        mode_.assign(count, -1);
        delay_.assign(count, 0);
        duration_.assign(count, 0);
        changed_.assign(count, 1);
        stockUsed_.assign(schedule.resources.size(), 0);
        usedPerDay_.assign(schedule.resources.size(), {});
        stockExcess_ = 0;
        dailyExcess_ = 0;
        projectDelay_ = 0;
        for (int sink : sinks_)
            projectDelay_ += std::max(0, -schedule.projectCriticalPathEndDateOf(sink));
        pending_.assign((count + 63) / 64, 0);
        firstPending_ = 0;
        for (std::size_t position = 0; position < count; ++position)
            markPending(static_cast<int>(position));
        ++version_;
    }

    bool hears_member_changes() const override { return true; }
    void on_member_changed(int /*unit*/, int allocation, bool /*joined*/) override {
        changed_[allocation] = 1;
        markPending(position_[allocation]);
        ++version_;
    }

    // Bumped on every change and reset: a component whose cached value was
    // taken at another version evaluates again.
    std::uint64_t version() const { return version_; }
    const ProjectJobSchedule& schedule() const { return *schedule_; }

    const std::vector<int>& startDate() {
        refresh();
        return startDate_;
    }
    const std::vector<int>& endDate() {
        refresh();
        return endDate_;
    }
    // Units over capacity, summed over the renewable resources and days.
    std::int64_t renewableExcess() {
        refresh();
        return dailyExcess_;
    }
    // Units over capacity, summed over the non-renewable resources.
    std::int64_t nonRenewableExcess() {
        refresh();
        return stockExcess_;
    }
    // Days past the critical-path end date, summed over the projects' SINKs.
    std::int64_t projectDelay() {
        refresh();
        return projectDelay_;
    }
    // The latest SINK end date. There is one SINK per project, so a scan.
    int makespan() {
        refresh();
        int latest = 0;
        for (int sink : sinks_) latest = std::max(latest, endDate_[sink]);
        return latest;
    }
    // How many allocations had their dates recomputed since the context was built.
    std::uint64_t recomputed() const { return recomputed_; }

private:
    struct Need {
        int resource;
        int units;
        int capacity;
    };
    // One execution mode of one job: its needs are needs_[first, daily) of the
    // non-renewable resources and needs_[daily, end) of the renewable ones.
    struct Mode {
        int duration;
        int first;
        int daily;
        int end;
    };

    void readFacts() {
        const ProjectJobSchedule& schedule = *schedule_;
        firstModeOfJob_.clear();
        modes_.clear();
        needs_.clear();
        for (const Job& job : schedule.jobs) {
            firstModeOfJob_.push_back(static_cast<int>(modes_.size()));
            for (const ExecutionMode& mode : job.executionModes) {
                Mode facts{mode.duration, static_cast<int>(needs_.size()), 0, 0};
                addNeeds(mode, /*renewable*/ false);
                facts.daily = static_cast<int>(needs_.size());
                addNeeds(mode, /*renewable*/ true);
                facts.end = static_cast<int>(needs_.size());
                modes_.push_back(facts);
            }
        }
        const int count = schedule.allocationCount();
        position_.assign(static_cast<std::size_t>(count), 0);
        for (int position = 0; position < count; ++position)
            position_[schedule.topologicalOrder[position]] = position;
        sinks_.clear();
        isSink_.assign(static_cast<std::size_t>(count), 0);
        firstPredecessor_.assign(1, 0);
        firstSuccessor_.assign(1, 0);
        predecessors_.clear();
        successors_.clear();
        for (int a = 0; a < count; ++a) {
            for (int p : schedule.allocations[a].predecessorAllocations) predecessors_.push_back(p);
            for (int s : schedule.successorAllocations[a]) successors_.push_back(position_[s]);
            firstPredecessor_.push_back(static_cast<int>(predecessors_.size()));
            firstSuccessor_.push_back(static_cast<int>(successors_.size()));
            if (schedule.jobTypeOf(a) != JobType::SINK) continue;
            sinks_.push_back(a);
            isSink_[a] = 1;
        }
    }
    void addNeeds(const ExecutionMode& mode, bool renewable) {
        for (const ResourceRequirement& requirement : mode.resourceRequirements) {
            const Resource& resource = schedule_->resources[requirement.resource];
            if (resource.renewable != renewable) continue;
            needs_.push_back({requirement.resource, requirement.requirement, resource.capacity});
        }
    }

    void markPending(int position) {
        const int word = position / 64;
        pending_[word] |= std::uint64_t{1} << (position % 64);
        firstPending_ = std::min(firstPending_, word);
    }
    // Successors sit later in the order, so one pass forward takes them all.
    void refresh() {
        const int words = static_cast<int>(pending_.size());
        for (int word = firstPending_; word < words; ++word) {
            while (pending_[word] != 0) {
                const int bit = optimaru::lowest_bit(pending_[word]);
                pending_[word] &= pending_[word] - 1;
                recompute(schedule_->topologicalOrder[word * 64 + bit]);
            }
        }
        firstPending_ = words;
    }

    void recompute(int a) {
        ++recomputed_;
        const int oldMode = mode_[a];
        if (changed_[a] != 0) readAssignment(a);
        const int mode = mode_[a];
        const int oldStart = startDate_[a];
        const int oldEnd = endDate_[a];
        int start = 0;
        for (int i = firstPredecessor_[a]; i < firstPredecessor_[a + 1]; ++i)
            start = std::max(start, endDate_[predecessors_[i]]);
        start += delay_[a];
        const int end = start + duration_[a];
        if (mode != oldMode) {
            use(oldMode, oldStart, oldEnd, -1);
            useStock(oldMode, -1);
            use(mode, start, end, +1);
            useStock(mode, +1);
        } else if (start != oldStart) {
            moveWindow(mode, oldStart, start);
        }
        startDate_[a] = start;
        if (end == oldEnd) return;
        endDate_[a] = end;
        if (isSink_[a] != 0) {
            const int due = schedule_->projectCriticalPathEndDateOf(a);
            projectDelay_ += std::max(0, end - due) - std::max(0, oldEnd - due);
        }
        for (int i = firstSuccessor_[a]; i < firstSuccessor_[a + 1]; ++i)
            markPending(successors_[i]);
    }
    // The delay, mode and duration of the value the allocation holds now.
    void readAssignment(int a) {
        changed_[a] = 0;
        const int value = schedule_->allocations[a].modeDelay;
        delay_[a] = value < 0 ? 0 : schedule_->delayOfValue(value);
        mode_[a] = value < 0 ? -1
                             : firstModeOfJob_[schedule_->allocations[a].job] +
                                       schedule_->executionModeIndexOfValue(a, value);
        duration_[a] = value < 0 ? 0 : modes_[mode_[a]].duration;
    }

    // The days [from, to) of a mode's renewable needs, taken or given back.
    void use(int mode, int from, int to, int sign) {
        if (from >= to || mode < 0) return;
        for (int n = modes_[mode].daily; n < modes_[mode].end; ++n) {
            const Need& need = needs_[n];
            shiftDays(daysOf(need.resource, to), from, to, sign * need.units, need.capacity);
        }
    }
    // The window of an allocation that keeps its mode moves from day `from` to
    // day `to`: only the days that one of the two windows covers change.
    void moveWindow(int mode, int from, int to) {
        if (mode < 0) return;
        const Mode& facts = modes_[mode];
        if (facts.daily == facts.end) return;
        const int step = std::min(std::abs(to - from), facts.duration);
        // Earlier: the first days are taken, the last given back. Later: the
        // other way round.
        const int first = std::min(from, to);
        const int last = std::max(from, to) + facts.duration;
        const int sign = to < from ? 1 : -1;
        for (int n = facts.daily; n < facts.end; ++n) {
            const Need& need = needs_[n];
            int* const used = daysOf(need.resource, last);
            shiftDays(used, first, first + step, sign * need.units, need.capacity);
            shiftDays(used, last - step, last, -sign * need.units, need.capacity);
        }
    }
    int* daysOf(int resource, int end) {
        std::vector<int>& days = usedPerDay_[resource];
        if (static_cast<int>(days.size()) < end) days.resize(static_cast<std::size_t>(end), 0);
        return days.data();
    }
    void shiftDays(int* used, int from, int to, int change, int capacity) {
        std::int64_t excess = 0;
        for (int day = from; day < to; ++day) {
            const int before = used[day];
            const int after = before + change;
            used[day] = after;
            excess += std::max(after, capacity) - std::max(before, capacity);
        }
        dailyExcess_ += excess;
    }
    void useStock(int mode, int sign) {
        if (mode < 0) return;
        for (int n = modes_[mode].first; n < modes_[mode].daily; ++n) {
            const Need& need = needs_[n];
            const std::int64_t capacity = need.capacity;
            const std::int64_t before = stockUsed_[need.resource];
            const std::int64_t after = before + std::int64_t{sign} * need.units;
            stockUsed_[need.resource] = after;
            stockExcess_ += std::max(after, capacity) - std::max(before, capacity);
        }
    }

    const ProjectJobSchedule* schedule_ = nullptr;
    // Facts, read at reset.
    std::vector<int> firstModeOfJob_;
    std::vector<Mode> modes_;
    std::vector<Need> needs_;
    std::vector<int> position_;  // per allocation, in the topological order
    std::vector<int> sinks_;
    std::vector<char> isSink_;
    // The precedence graph in flat arrays: the predecessors of allocation a
    // are predecessors_[firstPredecessor_[a], firstPredecessor_[a + 1]), and
    // its successors the same way, as positions.
    std::vector<int> firstPredecessor_;
    std::vector<int> predecessors_;
    std::vector<int> firstSuccessor_;
    std::vector<int> successors_;
    // The schedule as of the last read.
    std::vector<int> mode_;  // per allocation, an index into modes_, or -1
    std::vector<int> delay_;
    std::vector<int> duration_;
    std::vector<char> changed_;  // assigned anew since the last read
    std::vector<int> startDate_;
    std::vector<int> endDate_;
    std::vector<std::int64_t> stockUsed_;       // per resource
    std::vector<std::vector<int>> usedPerDay_;  // per resource, per day
    std::int64_t stockExcess_ = 0;
    std::int64_t dailyExcess_ = 0;
    std::int64_t projectDelay_ = 0;
    // The allocations to recompute, one bit per topological position.
    std::vector<std::uint64_t> pending_;
    int firstPending_ = 0;
    std::uint64_t version_ = 0;
    std::uint64_t recomputed_ = 0;
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_SCHEDULE_DATES_HPP
