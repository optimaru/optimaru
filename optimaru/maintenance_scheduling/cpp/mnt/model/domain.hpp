#ifndef MNT_DOMAIN_HPP
#define MNT_DOMAIN_HPP

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace mnt {

// The engine's own score, without a medium level. All costs are whole days and the default weights
// are integral, so soft stays exact.
using Score = optimaru::Score;

// Dates are epoch days: days since 1970-01-01, i.e. Python's date.toordinal() - 719163. kNoDate
// means that an optional date is not set.
constexpr std::int64_t kNoDate = std::numeric_limits<std::int64_t>::min();

// 0 = Monday .. 6 = Sunday (1970-01-01 was a Thursday).
inline int weekdayOf(std::int64_t epochDay) { return static_cast<int>(((epochDay % 7) + 10) % 7); }

inline bool isWeekend(std::int64_t epochDay) { return weekdayOf(epochDay) >= 5; }

// The exclusive end date after `businessDays` weekdays from startDate (it may be a Saturday). 0
// days end on startDate.
inline std::int64_t plusBusinessDays(std::int64_t startDate, int businessDays) {
    std::int64_t result = startDate;
    int addedDays = 0;
    while (addedDays < businessDays) {
        if (!isWeekend(result)) ++addedDays;
        ++result;
    }
    return result;
}

struct Crew {
    std::string id;
    std::string name;
};

// A job has two decisions, the start date and the crew, in one integer:
//
//   crewDate = startDateIndex * crewCount + crewIndex     (-1 = unassigned)
//
// startDateIndex is an index into MaintenanceSchedule::startDates. The end date follows from the
// start and the duration (MaintenanceSchedule::endDateFor).
struct Job {
    std::string id;
    std::string name;
    int durationInDays = 1;  // business days, weekends skipped

    std::int64_t minStartDate = kNoDate;  // inclusive; kNoDate = none
    std::int64_t maxEndDate = kNoDate;    // exclusive; kNoDate = none
    std::int64_t idealEndDate = kNoDate;  // exclusive; kNoDate = none

    std::vector<std::string> tags;  // a set; duplicates are ignored

    int crewDate = -1;  // the decision (-1 = unassigned)

    // Keeps crewDate as it is. The job still counts in the score.
    bool pinned = false;

    // The tags as ids, each once. Filled by ScoreCalculator::prepare.
    std::vector<int> tagIds;
};

// The problem and its solution. The calendar is [fromDate, toDate).
struct MaintenanceSchedule {
    std::int64_t fromDate = 0;  // inclusive
    std::int64_t toDate = 0;    // exclusive

    std::vector<Crew> crews;
    std::vector<Job> jobs;

    Score score;

    // Set by ScoreCalculator::prepare, which fills the fields below.
    bool prepared = false;

    int tagCount = 0;
    // The start dates: every weekday in [fromDate, toDate).
    std::vector<std::int64_t> startDates;
    int maxDuration = 0;
    // endDateByDur[dur * dateCount() + i] = plusBusinessDays(startDates[i], dur).
    std::vector<std::int64_t> endDateByDur;
    // The days any job can cover are [dayBase, dayBase + dayCount). The day counters are indexed by
    // epochDay - dayBase.
    std::int64_t dayBase = 0;
    int dayCount = 0;

    int crewCount() const { return static_cast<int>(crews.size()); }
    int dateCount() const { return static_cast<int>(startDates.size()); }
    int crewDateCount() const { return dateCount() * crewCount(); }
    int crewDateOf(int startDateIndex, int crewIndex) const {
        return startDateIndex * crewCount() + crewIndex;
    }
    int dateIndexOf(int crewDate) const { return crewDate / crewCount(); }
    int crewIndexOf(int crewDate) const { return crewDate % crewCount(); }

    // The end date from the table; needs prepare().
    std::int64_t endDateFor(int durationInDays, int startDateIndex) const {
        return endDateByDur[static_cast<std::size_t>(durationInDays) * dateCount() +
                            startDateIndex];
    }
};

}  // namespace mnt

// Entities are jobs, the variable is Job::crewDate, the values are the (start date, crew) pairs.
template <>
struct optimaru::SolutionTraits<mnt::MaintenanceSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const mnt::MaintenanceSchedule& s) {
        return static_cast<int>(s.jobs.size());
    }
    static int value_count(const mnt::MaintenanceSchedule& s) { return s.crewDateCount(); }
    static int value_of(const mnt::MaintenanceSchedule& s, int jobIndex) {
        return s.jobs[jobIndex].crewDate;
    }
    static void assign(mnt::MaintenanceSchedule& s, int jobIndex, int crewDate) {
        s.jobs[jobIndex].crewDate = crewDate;
    }
    static bool is_pinned(const mnt::MaintenanceSchedule& s, int jobIndex) {
        return s.jobs[jobIndex].pinned;
    }
};

#endif  // MNT_DOMAIN_HPP
