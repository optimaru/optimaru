#ifndef MNT_MOVE_CUSTOM_DATE_WINDOWS_HPP
#define MNT_MOVE_CUSTOM_DATE_WINDOWS_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "mnt/model/domain.hpp"

namespace mnt {

// Per job the first and the last start date worth proposing, as indices into
// MaintenanceSchedule::startDates. InsertJobMove and the solver's guided changes draw from them.
struct DateWindows {
    std::vector<int> lo, top;
};

// The start dates worth proposing per job, from the first that respects minStartDate (lo) to the
// last that ends by idealEndDate (top), within maxEndDate. End dates grow with the start, so each
// bound is a binary search.
inline DateWindows buildDateWindows(const MaintenanceSchedule& schedule) {
    const int dateCount = schedule.dateCount();
    DateWindows w;
    w.lo.reserve(schedule.jobs.size());
    w.top.reserve(schedule.jobs.size());
    for (const Job& job : schedule.jobs) {
        int lo = 0;
        if (job.minStartDate != kNoDate) {
            lo = static_cast<int>(std::lower_bound(schedule.startDates.begin(),
                                                   schedule.startDates.end(), job.minStartDate) -
                                  schedule.startDates.begin());
        }
        const std::int64_t* ends = schedule.endDateByDur.data() +
                                   static_cast<std::size_t>(job.durationInDays) * dateCount;
        auto lastEndingBy = [&](std::int64_t limit) {
            return static_cast<int>(std::upper_bound(ends, ends + dateCount, limit) - ends) - 1;
        };
        int hi = job.maxEndDate != kNoDate ? lastEndingBy(job.maxEndDate) : dateCount - 1;
        int top = job.idealEndDate != kNoDate ? lastEndingBy(job.idealEndDate) : hi;
        // No start satisfies both bounds: search the whole calendar for the least bad one.
        if (lo > hi || hi < 0) {
            lo = 0;
            hi = dateCount - 1;
        }
        top = std::clamp(top, lo, hi);
        w.lo.push_back(lo);
        w.top.push_back(top);
    }
    return w;
}

}  // namespace mnt

#endif  // MNT_MOVE_CUSTOM_DATE_WINDOWS_HPP
