#ifndef FP_DOMAIN_HPP
#define FP_DOMAIN_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/levels.hpp"

namespace fp {

// A timestamp in whole minutes from a common reference (the demo: Monday 00:00 of the schedule; the
// Python models: epoch minutes). kNoTime: the derived times of an unassigned job.
using Minutes = std::int64_t;

constexpr Minutes kNoTime = std::numeric_limits<std::int64_t>::min();

// Input bounds checked by ScoreCalculator::prepare: every time is within +-kMaxTime, and all job
// durations plus one longest cleanup per job add up to at most kMaxChainMinutes. An end time then
// stays below 2^41, a lateness sum below 2^63 and the squared makespans, summed over the lines, at
// most 2^62.
constexpr Minutes kMaxTime = std::int64_t{1} << 40;
constexpr Minutes kMaxChainMinutes = std::int64_t{1} << 31;

// Three score levels, folded into the engine's two:
//
//   engine.hard = hard
//   engine.soft = medium * kMediumUnit + soft
//
// Medium and soft are integers, so the fold is exact and keeps the order of the levels while |soft|
// < 10^10 (makespans up to ~10^5 minutes, or 70 days, per line) and |medium| < 9 * 10^5 (~625 days
// of late and unassigned minutes). These two limits are not enforced: past them the reported levels
// are still exact, but the search weighs a medium minute as 10^10 soft units. kMaxTime and
// kMaxChainMinutes keep every sum inside int64.
//
// toEngineScore and MediumFoldOf<PackagingSchedule> at the end of this header both use this
// constant. The weight of a medium constraint is in medium units, without the 10^10.
constexpr std::int64_t kMediumUnit = 10000000000LL;  // 10^10
constexpr optimaru::MediumFold kMediumFold =
        optimaru::MediumFold::into_soft(static_cast<double>(kMediumUnit));

using Score = optimaru::HardMediumSoftScore;

inline optimaru::Score toEngineScore(const Score& s) {
    return optimaru::to_engine_score(kMediumFold, s);
}

// Inverse of toEngineScore.
inline Score fromEngineScore(const optimaru::Score& e) {
    return optimaru::from_engine_score(kMediumFold, e);
}

// The cleaning time depends on the product before it on the line:
// PackagingSchedule::cleanupMinutes.
struct Product {
    std::string id;
    std::string name;
};

// A (previous, next) product pair with no cleanup entry: the two must never follow each other on a
// line. Scoring such neighbours throws std::invalid_argument, and Solver::solve refuses a problem
// whose search could produce them (ScoreCalculator::requireCleanupForSearch).
constexpr Minutes kMissingCleanup = -1;

// Assigned to lines through Line::operator_index.
struct Operator {
    std::string id;
};

// An element of a line's job list. The derived fields follow from its place in the list:
//
//   startCleaning(first job)  = line.startDateTime
//   startProduction(first)    = line.startDateTime
//   startCleaning(other)      = end of the previous job
//   startProduction(other)    = startCleaning + cleanup(previous product, this product)
//   end                       = startProduction + duration
//
// ScoreCalculator::updateShadowVariables writes them. During a solve the constraints read the same
// times from detail::LineTimes.
struct Job {
    std::string id;
    std::string name;
    int productIndex = -1;
    Minutes durationMinutes = 0;
    Minutes minStartTime = 0;  // data only: no constraint reads it
    Minutes idealEndTime = 0;
    Minutes maxEndTime = 0;
    int priority = 1;  // data only, no constraint reads it; higher = higher priority

    // A pinned job keeps its line and position, or stays unassigned, and is scored like any other.
    // The engine sees only the unpinned jobs (SolutionTraits below), so the pinned jobs of a line
    // must come first on it; ScoreCalculator::prepare checks that.
    bool pinned = false;

    // Derived, see above.
    int lineIndex = -1;  // -1 = unassigned (on no line)
    Minutes startCleaningDateTime = kNoTime;
    Minutes startProductionDateTime = kNoTime;
    Minutes endDateTime = kNoTime;
};

// `jobs` is the decision: the jobs in production order. The engine searches one variable, so
// fp::Solver reassigns operator_index, the second decision, after a search (see solver.hpp).
struct Line {
    std::string id;
    std::string name;
    Minutes startDateTime = 0;
    int operator_index = -1;  // -1 = unassigned (no operator)
    std::vector<int> jobs;    // ordered job indices
};

// The problem and its solution. The engine sees unassignedJobs as one extra list (the pool), so a
// move can unassign a job by relocating it there. A job in no list at all is placed by the
// construction, possibly into the pool.
struct PackagingSchedule {
    Minutes fromMinute = 0;  // work calendar start (midnight); no constraint reads it
    Minutes toMinute = 0;    // its end (midnight, exclusive)

    std::vector<Product> products;
    // [previousProduct * products.size() + product]; kMissingCleanup where a pair has no entry.
    std::vector<Minutes> cleanupMinutes;
    std::vector<Operator> operators;
    std::vector<Line> lines;
    std::vector<Job> jobs;
    std::vector<int> unassignedJobs;  // the pool

    Score score;

    // Set by ScoreCalculator::prepare. After changing jobs, pins, lines, products or the cleanup
    // matrix call ScoreCalculator::refresh, or the old engine view stays in use. Solver::solve and
    // the Python entry points do.
    bool prepared = false;

    // The engine view, filled by ScoreCalculator::prepare: elements [0, engineToJob.size()) are the
    // unpinned jobs, and each list is shown without its pinned prefix.
    std::vector<int> engineToJob;      // engine element id -> job index
    std::vector<int> jobToEngine;      // job index -> element id (-1 pinned)
    std::vector<int> pinnedPrefixLen;  // per list: lines then the pool

    int lineCount() const { return static_cast<int>(lines.size()); }
    int listCountWithPool() const { return lineCount() + 1; }

    const std::vector<int>& rawList(int listIndex) const {
        return listIndex < lineCount() ? lines[listIndex].jobs : unassignedJobs;
    }
    std::vector<int>& rawList(int listIndex) {
        return listIndex < lineCount() ? lines[listIndex].jobs : unassignedJobs;
    }

    // The cleaning minutes when `product` follows `previousProduct`; kMissingCleanup without an
    // entry (the caller throws).
    Minutes cleanup(int previousProduct, int product) const {
        return cleanupMinutes[static_cast<std::size_t>(previousProduct) * products.size() +
                              static_cast<std::size_t>(product)];
    }
};

}  // namespace fp

// How the engine reads and edits the solution: the lists are the lines plus the unassigned pool,
// the elements are the unpinned jobs. Positions and ids are translated so that the engine never
// sees a pinned job and cannot move it. ScoreCalculator::prepare must run first.
template <>
struct optimaru::SolutionTraits<fp::PackagingSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Sequence;

    static int list_count(const fp::PackagingSchedule& s) { return s.listCountWithPool(); }
    // The pool of a reference plan holds nothing to keep (DisruptionReference::of). A reference
    // must be prepared to be read.
    static int unassigned_list(const fp::PackagingSchedule& s) { return s.lineCount(); }
    static bool readable(const fp::PackagingSchedule& s) { return s.prepared; }
    static int element_count(const fp::PackagingSchedule& s) {
        return static_cast<int>(s.engineToJob.size());
    }
    static int list_size(const fp::PackagingSchedule& s, int l) {
        return static_cast<int>(s.rawList(l).size()) - s.pinnedPrefixLen[l];
    }
    static int element_at(const fp::PackagingSchedule& s, int l, int p) {
        return s.jobToEngine[s.rawList(l)[s.pinnedPrefixLen[l] + p]];
    }
    static void insert_element(fp::PackagingSchedule& s, int l, int p, int element) {
        std::vector<int>& list = s.rawList(l);
        list.insert(list.begin() + s.pinnedPrefixLen[l] + p, s.engineToJob[element]);
    }
    static int remove_element(fp::PackagingSchedule& s, int l, int p) {
        std::vector<int>& list = s.rawList(l);
        const int job = list[s.pinnedPrefixLen[l] + p];
        list.erase(list.begin() + s.pinnedPrefixLen[l] + p);
        return s.jobToEngine[job];
    }
    static void reverse_segment(fp::PackagingSchedule& s, int l, int first, int last) {
        std::vector<int>& list = s.rawList(l);
        std::reverse(list.begin() + s.pinnedPrefixLen[l] + first,
                     list.begin() + s.pinnedPrefixLen[l] + last + 1);
    }
};

// The decomposed calculator folds the medium level with the domain's kMediumFold.
template <>
struct optimaru::MediumFoldOf<fp::PackagingSchedule> {
    static constexpr optimaru::MediumFold value = fp::kMediumFold;
};

#endif  // FP_DOMAIN_HPP
