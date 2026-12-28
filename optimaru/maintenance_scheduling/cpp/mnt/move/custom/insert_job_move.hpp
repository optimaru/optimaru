#ifndef MNT_MOVE_CUSTOM_INSERT_JOB_MOVE_HPP
#define MNT_MOVE_CUSTOM_INSERT_JOB_MOVE_HPP

#include <random>
#include <utility>
#include <vector>

#include "mnt/model/domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/utils/random.hpp"

namespace mnt {

// Per job the first and the last start date worth proposing, as indices into
// MaintenanceSchedule::startDates (see buildDateWindows in solver.cpp).
struct DateWindows {
    std::vector<int> lo, top;
};

// A job goes to a date of its window, on its own crew or another one, and the crew's jobs in its
// way are pushed: those that start on that date or later go later, those that started before go
// earlier, each as little as it has to. The crew stays free of conflicts; the score decides what
// the new dates of the pushed jobs cost. A push outside the calendar or into a pinned job is no
// move.
//
// On a crew without idle days a change always hits another job (hard), and a swap fits only two
// jobs of one length.
class InsertJobMove final : public optimaru::BatchMove<MaintenanceSchedule> {
public:
    // `calculator` tells who is where and must outlive the move.
    InsertJobMove(const optimaru::DecomposedObjective<MaintenanceSchedule>& calculator,
                  DateWindows windows)
        : calculator_(&calculator), windows_(std::move(windows)) {}

    const char* name() const override { return "insertJob"; }

    bool propose(const MaintenanceSchedule& schedule, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        const int job = optimaru::random_index(rng, static_cast<int>(schedule.jobs.size()));
        const Job& inserted = schedule.jobs[job];
        if (inserted.pinned || inserted.crewDate < 0) return false;
        const int lo = windows_.lo[job];
        const int start = lo + optimaru::random_index(rng, windows_.top[job] - lo + 1);
        const int crew = optimaru::random_bool(rng, 0.5)
                                 ? schedule.crewIndexOf(inserted.crewDate)
                                 : optimaru::random_index(rng, schedule.crewCount());
        if (schedule.crewDateOf(start, crew) == inserted.crewDate) return false;
        changes.push_back({job, schedule.crewDateOf(start, crew)});

        // Later: `free` is the first day after everything placed so far.
        int free = start + inserted.durationInDays;
        for (int date = start; date < free && date < schedule.dateCount(); ++date) {
            for (int other : jobsAt(schedule, date, crew)) {
                const Job& pushed = schedule.jobs[other];
                if (other == job || pushed.durationInDays <= 0) continue;
                if (pushed.pinned || free >= schedule.dateCount()) return false;
                changes.push_back({other, schedule.crewDateOf(free, crew)});
                free += pushed.durationInDays;
            }
        }
        int taken = start;
        for (int date = start - 1; date >= 0 && date + schedule.maxDuration > taken; --date) {
            for (int other : jobsAt(schedule, date, crew)) {
                const Job& pushed = schedule.jobs[other];
                if (other == job || date + pushed.durationInDays <= taken) continue;
                taken -= pushed.durationInDays;
                if (pushed.pinned || taken < 0) return false;
                changes.push_back({other, schedule.crewDateOf(taken, crew)});
            }
        }
        return true;
    }

private:
    const std::vector<int>& jobsAt(const MaintenanceSchedule& schedule, int date, int crew) const {
        return calculator_->members_of(schedule.crewDateOf(date, crew));
    }

    const optimaru::DecomposedObjective<MaintenanceSchedule>* calculator_;
    DateWindows windows_;
};

}  // namespace mnt

#endif  // MNT_MOVE_CUSTOM_INSERT_JOB_MOVE_HPP
