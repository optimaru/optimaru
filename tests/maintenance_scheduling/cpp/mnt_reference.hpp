#ifndef MNT_TEST_REFERENCE_HPP
#define MNT_TEST_REFERENCE_HPP

// The default score of a maintenance schedule by hand, without the components: the tests compare
// the default assembly with it. A constraint that gets a default weight needs its term here.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "mnt/constraints.hpp"
#include "mnt/model/domain.hpp"

namespace mnt::reference {

// The components' own default weights. They are integral, so the score is computed exactly, in
// int64.
inline constexpr auto kCrewWeight = static_cast<std::int64_t>(CrewConflictCost::kDefaultWeight);
inline constexpr auto kMinStartWeight = static_cast<std::int64_t>(MinStartDateCost::kDefaultWeight);
inline constexpr auto kMaxEndWeight = static_cast<std::int64_t>(MaxEndDateCost::kDefaultWeight);
inline constexpr auto kBeforeIdealWeight =
        static_cast<std::int64_t>(BeforeIdealEndDateCost::kDefaultWeight);
inline constexpr auto kAfterIdealWeight =
        static_cast<std::int64_t>(AfterIdealEndDateCost::kDefaultWeight);
inline constexpr auto kTagWeight = static_cast<std::int64_t>(TagConflictCost::kDefaultWeight);
static_assert(kCrewWeight == CrewConflictCost::kDefaultWeight &&
                      kMinStartWeight == MinStartDateCost::kDefaultWeight &&
                      kMaxEndWeight == MaxEndDateCost::kDefaultWeight &&
                      kBeforeIdealWeight == BeforeIdealEndDateCost::kDefaultWeight &&
                      kAfterIdealWeight == AfterIdealEndDateCost::kDefaultWeight &&
                      kTagWeight == TagConflictCost::kDefaultWeight,
              "the full recompute assumes integral default weights");
static_assert(CrewConflictCost::kDefaultLevel == optimaru::Level::Hard &&
                      MinStartDateCost::kDefaultLevel == optimaru::Level::Hard &&
                      MaxEndDateCost::kDefaultLevel == optimaru::Level::Hard &&
                      BeforeIdealEndDateCost::kDefaultLevel == optimaru::Level::Soft &&
                      AfterIdealEndDateCost::kDefaultLevel == optimaru::Level::Soft &&
                      TagConflictCost::kDefaultLevel == optimaru::Level::Soft,
              "the full recompute assumes the default levels");

// After ScoreCalculator::prepare().
inline Score score(const MaintenanceSchedule& schedule) {
    Score score;
    const int dayCount = schedule.dayCount;

    // Jobs per crew and day, and per tag and day.
    std::vector<int> crewDayCnt(static_cast<std::size_t>(schedule.crewCount()) * dayCount, 0);
    std::vector<int> tagDayCnt(static_cast<std::size_t>(schedule.tagCount) * dayCount, 0);

    std::int64_t minStartViolation = 0;
    std::int64_t maxEndViolation = 0;
    std::int64_t beforeIdeal = 0;
    std::int64_t afterIdeal = 0;

    for (const Job& job : schedule.jobs) {
        if (job.crewDate < 0) continue;
        const int dateIndex = schedule.dateIndexOf(job.crewDate);
        const int crewIndex = schedule.crewIndexOf(job.crewDate);
        const std::int64_t startDate = schedule.startDates[dateIndex];
        const std::int64_t endDate = schedule.endDateFor(job.durationInDays, dateIndex);

        if (job.minStartDate != kNoDate && startDate < job.minStartDate)
            minStartViolation += job.minStartDate - startDate;
        if (job.maxEndDate != kNoDate && endDate > job.maxEndDate)
            maxEndViolation += endDate - job.maxEndDate;
        if (job.idealEndDate != kNoDate) {
            if (endDate < job.idealEndDate)
                beforeIdeal += job.idealEndDate - endDate;
            else if (endDate > job.idealEndDate)
                afterIdeal += endDate - job.idealEndDate;
        }

        for (std::int64_t day = startDate; day < endDate; ++day) {
            const int offset = static_cast<int>(day - schedule.dayBase);
            ++crewDayCnt[static_cast<std::size_t>(crewIndex) * dayCount + offset];
            for (int tag : job.tagIds) {
                ++tagDayCnt[static_cast<std::size_t>(tag) * dayCount + offset];
            }
        }
    }

    std::int64_t crewOverlap = 0;
    for (std::int64_t c : crewDayCnt) crewOverlap += c * (c - 1) / 2;
    std::int64_t tagOverlap = 0;
    for (std::int64_t c : tagDayCnt) tagOverlap += c * (c - 1) / 2;

    score.hard = -(kCrewWeight * crewOverlap + kMinStartWeight * minStartViolation +
                   kMaxEndWeight * maxEndViolation);
    score.soft = static_cast<double>(-(kBeforeIdealWeight * beforeIdeal + kTagWeight * tagOverlap +
                                       kAfterIdealWeight * afterIdeal));
    return score;
}

}  // namespace mnt::reference

#endif  // MNT_TEST_REFERENCE_HPP
