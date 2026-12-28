#ifndef PJS_DOMAIN_HPP
#define PJS_DOMAIN_HPP

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"

namespace pjs {

// Three score levels, folded into the engine's two:
//
//   engine.hard = hard
//   engine.soft = medium * kMediumUnit + soft
//
// Medium and soft are whole days, so the fold is exact and keeps the order of the levels while
// |medium| < ~9 * 10^6 and |soft| < 10^9. Both are at most allocationCount * (maxDelay +
// maxDuration).
//
// toEngineScore and MediumFoldOf<ProjectJobSchedule> at the end of this header both use this
// constant. The weight of a medium constraint is in medium units, without the 10^9.
constexpr std::int64_t kMediumUnit = 1000000000LL;
constexpr optimaru::MediumFold kMediumFold =
        optimaru::MediumFold::into_soft(static_cast<double>(kMediumUnit));

using Score = optimaru::HardMediumSoftScore;

// On the medium or soft level of Solver::Config::target_score: compare hard only.
// stop_at_first_feasible passes (0, kNoLevelFloor, kNoLevelFloor).
using optimaru::kNoLevelFloor;

inline optimaru::Score toEngineScore(const Score& s) {
    return optimaru::to_engine_score(kMediumFold, s);
}

// A best-score limit (Solver::Config::target_score) as an engine score.
inline optimaru::Score toEngineScoreLimit(const Score& limit) {
    return optimaru::to_engine_score_limit(kMediumFold, limit);
}

// Inverse of toEngineScore.
inline Score fromEngineScore(const optimaru::Score& e) {
    return optimaru::from_engine_score(kMediumFold, e);
}

// Every project has one SOURCE and one SINK job, its start and end milestones, of duration 0. Their
// allocations are always pinned.
enum class JobType { SOURCE, STANDARD, SINK };

// Dates are day indices. releaseDate only counts in criticalPathEndDate(), for projectDelayCost: it
// does not hold back the start of the project.
struct Project {
    std::string id;
    int releaseDate = 0;
    int criticalPathDuration = 0;

    int criticalPathEndDate() const { return releaseDate + criticalPathDuration; }
};

// A resource of all projects (always renewable) or of one. A renewable capacity is per day (people,
// machines), any other over the whole horizon (a budget). No constraint reads `project`.
struct Resource {
    std::string id;
    int capacity = 0;
    bool renewable = true;
    int project = -1;  // index into ProjectJobSchedule::projects, -1 = global
};

struct ResourceRequirement {
    int resource = 0;  // index into ProjectJobSchedule::resources
    int requirement = 0;
};

struct ExecutionMode {
    std::string id;
    int duration = 0;  // in days
    std::vector<ResourceRequirement> resourceRequirements;
};

// Has at least one execution mode. The precedences are on the allocations.
struct Job {
    std::string id;
    int project = 0;  // index into ProjectJobSchedule::projects
    JobType jobType = JobType::STANDARD;
    std::vector<ExecutionMode> executionModes;
};

// One per job, with two decisions, the execution mode and the delay in [0, delayRangeSize), in one
// integer:
//
//   modeDelay = delay * maxModeCount + modeSlot       (-1 = unassigned)
//
// maxModeCount is the highest number of modes of any job (computed by prepare()). A job with fewer
// modes takes the slot modulo its own mode count, so every value is valid for every job.
//
// The dates follow from the values: predecessorsDoneDate -> startDate -> endDate. An unassigned
// allocation has delay and duration 0 and uses no resource. The fields hold the dates of the last
// ScoreCalculator::score; a search keeps its own (ScheduleDates).
struct Allocation {
    std::string id;
    int job = 0;  // index into ProjectJobSchedule::jobs
    // Indices into ProjectJobSchedule::allocations; no cycles. prepare() derives the successors.
    std::vector<int> predecessorAllocations;

    int modeDelay = -1;  // the decision, see above; -1 = unassigned

    // Keeps modeDelay as it is. SOURCE and SINK allocations are pinned without it.
    bool pinned = false;

    // Derived, see above.
    int predecessorsDoneDate = 0;
    int startDate = 0;
    int endDate = 0;
};

// The problem and its solution.
struct ProjectJobSchedule {
    std::vector<Project> projects;
    std::vector<Resource> resources;
    std::vector<Job> jobs;
    std::vector<Allocation> allocations;

    // Delays are 0..delayRangeSize - 1.
    int delayRangeSize = 500;

    Score score;

    // Set by ScoreCalculator::prepare, which checks the instance and fills the fields below.
    bool prepared = false;

    int maxModeCount = 1;
    std::vector<int> topologicalOrder;                   // allocation indices, sources first
    std::vector<std::vector<int>> successorAllocations;  // the inverse of the predecessors

    int allocationCount() const { return static_cast<int>(allocations.size()); }
    int value_count() const { return delayRangeSize * maxModeCount; }
    int executionModeCountOf(int allocationIndex) const {
        return static_cast<int>(jobs[allocations[allocationIndex].job].executionModes.size());
    }
    int valueOf(int delay, int modeSlot) const { return delay * maxModeCount + modeSlot; }
    int delayOfValue(int value) const { return value / maxModeCount; }
    int modeSlotOfValue(int value) const { return value % maxModeCount; }
    // The execution mode of a value: slot modulo the job's own mode count.
    int executionModeIndexOfValue(int allocationIndex, int value) const {
        return modeSlotOfValue(value) % executionModeCountOf(allocationIndex);
    }
    const ExecutionMode& executionModeOf(int allocationIndex, int value) const {
        const Job& job = jobs[allocations[allocationIndex].job];
        return job.executionModes[executionModeIndexOfValue(allocationIndex, value)];
    }
    JobType jobTypeOf(int allocationIndex) const {
        return jobs[allocations[allocationIndex].job].jobType;
    }
    int projectCriticalPathEndDateOf(int allocationIndex) const {
        return projects[jobs[allocations[allocationIndex].job].project].criticalPathEndDate();
    }
};

}  // namespace pjs

// Entities are allocations, the variable is Allocation::modeDelay, the values are the (delay, mode
// slot) pairs. value_count reads maxModeCount, so ScoreCalculator::prepare must have run.
template <>
struct optimaru::SolutionTraits<pjs::ProjectJobSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const pjs::ProjectJobSchedule& s) { return s.allocationCount(); }
    static int value_count(const pjs::ProjectJobSchedule& s) { return s.value_count(); }
    static int value_of(const pjs::ProjectJobSchedule& s, int allocationIndex) {
        return s.allocations[allocationIndex].modeDelay;
    }
    static void assign(pjs::ProjectJobSchedule& s, int allocationIndex, int value) {
        s.allocations[allocationIndex].modeDelay = value;
    }
    static bool is_pinned(const pjs::ProjectJobSchedule& s, int allocationIndex) {
        return s.jobTypeOf(allocationIndex) != pjs::JobType::STANDARD ||
               s.allocations[allocationIndex].pinned;
    }
};

// The decomposed calculator folds the medium level with the domain's kMediumFold.
template <>
struct optimaru::MediumFoldOf<pjs::ProjectJobSchedule> {
    static constexpr optimaru::MediumFold value = pjs::kMediumFold;
};

#endif  // PJS_DOMAIN_HPP
