#ifndef PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_HPP
#define PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_HPP

// The serial schedule generation scheme, in a header so that your own moves can use it as
// SerialScheduleMove does (docs/build-extensions.md). serialSchedule places the allocations by a
// key, serialScheduleInOrder by a list, each as early as its predecessors and the renewable
// resources allow; justifyRight gives the order of the schedule pushed to the right. Non-renewable
// resources depend on the modes only and are left to the score.

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "pjs/model/domain.hpp"

namespace pjs {

// What the placed allocations take of each renewable resource: [resource][day]. A day past the end
// of a vector takes nothing.
using RenewableUsage = std::vector<std::vector<int>>;

// Empties the profile but keeps its size.
inline void clearUsage(const ProjectJobSchedule& schedule, RenewableUsage& usage) {
    const int resourceCount = static_cast<int>(schedule.resources.size());
    if (static_cast<int>(usage.size()) != resourceCount) usage.assign(resourceCount, {});
    for (std::vector<int>& days : usage) std::fill(days.begin(), days.end(), 0);
}

// What the mode takes of the resource, summed: it may name it in several requirements.
inline int resourceNeedOf(const ExecutionMode& mode, int resource) {
    int need = 0;
    for (const ResourceRequirement& requirement : mode.resourceRequirements) {
        if (requirement.resource == resource) need += requirement.requirement;
    }
    return need;
}

// Adds the mode's renewable requirements on the days [start, end).
inline void occupy(const ProjectJobSchedule& schedule, RenewableUsage& usage,
                   const ExecutionMode& mode, int start, int end) {
    if (end <= start) return;
    for (const ResourceRequirement& requirement : mode.resourceRequirements) {
        if (!schedule.resources[requirement.resource].renewable) continue;
        std::vector<int>& days = usage[requirement.resource];
        if (static_cast<int>(days.size()) < end) days.resize(end, 0);
        for (int day = start; day < end; ++day) days[day] += requirement.requirement;
    }
}

// The smallest delay, up to lastDelay, at which the mode fits the profile for its whole duration
// from `done` on; lastDelay when none does. A requirement above the capacity fits nowhere and is
// ignored: the score counts it wherever the allocation goes.
inline int earliestDelay(const ProjectJobSchedule& schedule, const RenewableUsage& usage,
                         const ExecutionMode& mode, int done, int lastDelay) {
    if (mode.duration == 0) return 0;
    int delay = 0;
    while (delay < lastDelay) {
        const int start = done + delay;
        int blocked = -1;  // the last day of the span that is full
        for (const ResourceRequirement& requirement : mode.resourceRequirements) {
            const Resource& resource = schedule.resources[requirement.resource];
            const int need = resourceNeedOf(mode, requirement.resource);
            if (!resource.renewable || need > resource.capacity) continue;
            const std::vector<int>& days = usage[requirement.resource];
            const int room = resource.capacity - need;
            const int last = std::min(start + mode.duration, static_cast<int>(days.size())) - 1;
            for (int day = last; day >= start && day > blocked; --day) {
                if (days[day] > room) {
                    blocked = day;
                    break;
                }
            }
        }
        if (blocked < 0) return delay;
        delay = blocked + 1 - done;
    }
    return lastDelay;
}

// The latest start in [earliest, latest] at which the mode fits the profile for its whole duration;
// `earliest` when none does.
inline int latestStart(const ProjectJobSchedule& schedule, const RenewableUsage& usage,
                       const ExecutionMode& mode, int earliest, int latest) {
    if (mode.duration == 0) return std::max(earliest, latest);
    int start = latest;
    while (start > earliest) {
        int blocked = -1;  // the first day of the span that is full
        for (const ResourceRequirement& requirement : mode.resourceRequirements) {
            const Resource& resource = schedule.resources[requirement.resource];
            const int need = resourceNeedOf(mode, requirement.resource);
            if (!resource.renewable || need > resource.capacity) continue;
            const std::vector<int>& days = usage[requirement.resource];
            const int room = resource.capacity - need;
            const int end = std::min(start + mode.duration, static_cast<int>(days.size()));
            for (int day = start; day < end && (blocked < 0 || day < blocked); ++day) {
                if (days[day] > room) {
                    blocked = day;
                    break;
                }
            }
        }
        if (blocked < 0) return start;
        start = blocked - mode.duration;
    }
    return earliest;
}

// Buffers of the decoder, kept from one call to the next.
struct SerialScheduleScratch {
    RenewableUsage usage;      // the renewable profile
    std::vector<int> pending;  // per allocation: predecessors not placed yet
    std::vector<int> ready;    // heap of the allocations that can be placed
    std::vector<int> byEnd;    // justifyRight: the allocations, the last end first
    std::vector<int> late;     // justifyRight: per allocation, its start pushed right
};

namespace detail {

// Places allocation `a` as early as its predecessors (all placed) and the profile allow, or at the
// delay of its value when it is pinned, and takes its resources.
inline void placeSerially(const ProjectJobSchedule& schedule, const std::vector<int>& value, int a,
                          int lastDelay, std::vector<int>& start, std::vector<int>& end,
                          std::vector<int>& planned, RenewableUsage& usage) {
    using Traits = optimaru::SolutionTraits<ProjectJobSchedule>;
    const Allocation& allocation = schedule.allocations[a];
    int done = 0;
    for (int p : allocation.predecessorAllocations) done = std::max(done, end[p]);
    const ExecutionMode& mode = schedule.executionModeOf(a, value[a]);
    int delay = schedule.delayOfValue(value[a]);
    if (!Traits::is_pinned(schedule, a)) {
        delay = earliestDelay(schedule, usage, mode, done, lastDelay);
    }
    start[a] = done + delay;
    end[a] = start[a] + mode.duration;
    occupy(schedule, usage, mode, start[a], end[a]);
    planned[a] = schedule.valueOf(delay, schedule.modeSlotOfValue(value[a]));
}

}  // namespace detail

// Of the allocations whose predecessors are all placed, the one with the smallest `key` goes next
// (ties: the smallest `position`, its place in schedule.topologicalOrder), at the smallest delay at
// which its mode fits the profile (earliestDelay). A pinned allocation keeps its delay and takes
// its resources whatever is left.
//
// `value` gives the mode of each allocation, and the delay of a pinned one. Writes per allocation
// its `start`, `end` and `planned`, the value with its mode and new delay (resized to the
// allocation count). A schedule within capacity, placed again in the order of its starts, never
// ends later.
inline void serialSchedule(const ProjectJobSchedule& schedule, const std::vector<int>& value,
                           const std::vector<std::int64_t>& key, const std::vector<int>& position,
                           std::vector<int>& start, std::vector<int>& end,
                           std::vector<int>& planned, SerialScheduleScratch& scratch) {
    const int count = schedule.allocationCount();
    start.resize(count);
    end.resize(count);
    planned.resize(count);
    std::vector<int>& pending = scratch.pending;
    std::vector<int>& ready = scratch.ready;
    pending.resize(count);
    ready.clear();
    for (int a = 0; a < count; ++a) {
        pending[a] = static_cast<int>(schedule.allocations[a].predecessorAllocations.size());
        if (pending[a] == 0) ready.push_back(a);
    }
    const auto later = [&key, &position](int a, int b) {
        return key[a] != key[b] ? key[a] > key[b] : position[a] > position[b];
    };
    std::make_heap(ready.begin(), ready.end(), later);
    clearUsage(schedule, scratch.usage);
    const int lastDelay = schedule.delayRangeSize - 1;
    while (!ready.empty()) {
        std::pop_heap(ready.begin(), ready.end(), later);
        const int a = ready.back();
        ready.pop_back();
        detail::placeSerially(schedule, value, a, lastDelay, start, end, planned, scratch.usage);
        for (int successor : schedule.successorAllocations[a]) {
            if (--pending[successor] == 0) {
                ready.push_back(successor);
                std::push_heap(ready.begin(), ready.end(), later);
            }
        }
    }
}

// The same with a list instead of keys: `order` names every allocation once, each after all its
// predecessors. Cheaper, without the heap of ready allocations.
//
// Only debug builds check the order. In a release build an allocation listed before a predecessor
// reads that predecessor's `end` from before the call, and one left out keeps its `start`, `end`
// and `planned`.
inline void serialScheduleInOrder(const ProjectJobSchedule& schedule, const std::vector<int>& value,
                                  const std::vector<int>& order, std::vector<int>& start,
                                  std::vector<int>& end, std::vector<int>& planned,
                                  SerialScheduleScratch& scratch) {
    const int count = schedule.allocationCount();
    assert(static_cast<int>(order.size()) == count);
#ifndef NDEBUG
    std::vector<char> listed(count, 0);
    for (int a : order) {
        assert(a >= 0 && a < count && !listed[a]);
        for (int p : schedule.allocations[a].predecessorAllocations) assert(listed[p]);
        listed[a] = 1;
    }
#endif
    start.resize(count);
    end.resize(count);
    planned.resize(count);
    clearUsage(schedule, scratch.usage);
    const int lastDelay = schedule.delayRangeSize - 1;
    for (int a : order) {
        detail::placeSerially(schedule, value, a, lastDelay, start, end, planned, scratch.usage);
    }
}

// Pushes the schedule to the right: from the last end back, each allocation that is not pinned goes
// as late as its successors and the renewable resources allow. Placing the allocations again in the
// order of those starts (serialSchedule) completes a forward-backward pass: the schedule ends no
// later, and often earlier.
//
// `start` and `end` are the dates under `value`. Adds twice the days its start moves to each `key`,
// so a key of twice the start ranks by the pushed starts.
inline void justifyRight(const ProjectJobSchedule& schedule, const std::vector<int>& value,
                         const std::vector<int>& start, const std::vector<int>& end,
                         const std::vector<int>& position, std::vector<std::int64_t>& key,
                         SerialScheduleScratch& scratch) {
    using Traits = optimaru::SolutionTraits<ProjectJobSchedule>;
    const int count = schedule.allocationCount();
    std::vector<int>& byEnd = scratch.byEnd;
    std::vector<int>& late = scratch.late;
    byEnd.resize(count);
    for (int a = 0; a < count; ++a) byEnd[a] = a;
    std::sort(byEnd.begin(), byEnd.end(), [&end, &position](int a, int b) {
        return end[a] != end[b] ? end[a] > end[b] : position[a] > position[b];
    });
    clearUsage(schedule, scratch.usage);
    late.resize(count);
    // Successors come before their predecessors here: a successor starts no earlier than its
    // predecessor ends, and on equal ends the later topological position goes first. So its late
    // start is written when a predecessor reads it, and `limit - duration` is never before the
    // predecessor's current start.
    for (int a : byEnd) {
        const ExecutionMode& mode = schedule.executionModeOf(a, value[a]);
        int pushed = start[a];
        if (!Traits::is_pinned(schedule, a) && !schedule.successorAllocations[a].empty()) {
            int limit = late[schedule.successorAllocations[a].front()];
            for (int successor : schedule.successorAllocations[a]) {
                limit = std::min(limit, late[successor]);
            }
            pushed = latestStart(schedule, scratch.usage, mode, start[a], limit - mode.duration);
        }
        late[a] = pushed;
        occupy(schedule, scratch.usage, mode, pushed, pushed + mode.duration);
        key[a] += 2 * static_cast<std::int64_t>(pushed - start[a]);
    }
}

}  // namespace pjs

#endif  // PJS_MOVE_CUSTOM_SERIAL_SCHEDULE_HPP
