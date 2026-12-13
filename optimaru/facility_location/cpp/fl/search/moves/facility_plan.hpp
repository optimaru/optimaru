#ifndef FL_SEARCH_MOVES_FACILITY_PLAN_HPP
#define FL_SEARCH_MOVES_FACILITY_PLAN_HPP

// What the facility moves stand on, in a header so that a move of a build's own
// (docs/extending.md, "A build's own moves") can use it as the use case's moves do:
//   - buildFacilityPreference and buildNearestConsumers, the two distance-ordered
//     shortlists (per consumer its nearest facilities, per facility its nearest
//     consumers);
//   - FacilityPlan, a reassignment planned off the editor: its census, the add step
//     (a consumer to its nearest facility with room) and the pull step (a facility
//     with room takes the consumers nearer to it), written to the editor in one batch;
//   - OpenFacilityMove, the pull step on its own: open a closed facility and let it
//     take the consumers nearer to it (Solver::Config::open_facility_moves, off by
//     default).
// SwapFacilityMove (solver.cpp) is the census, the add step for the consumers of the
// facility it closes and the pull step from the one it opens.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "optimaru/search/operators.hpp"
#include "optimaru/solution/editor.hpp"

namespace fl {

// Per facility, the `reach` nearest consumers in ascending distance
// (flattened facilityIndex * reach + rank): whom the pull step looks at
// for a facility that has room. In meters, like every nearness here: a
// consumer's distance_weight scales its cost, not where it stands (ranking by
// weighted distance would change the search, measured on meters). `reach` is
// at most consumerCount().
inline std::shared_ptr<std::vector<int>> buildNearestConsumers(
        const FacilityLocationProblem& problem, int reach) {
    auto nearest = std::make_shared<std::vector<int>>(
            static_cast<std::size_t>(problem.facilityCount()) * reach);
    std::vector<std::pair<std::int64_t, int>> byDistance;
    byDistance.reserve(problem.consumers.size());
    for (int f = 0; f < problem.facilityCount(); ++f) {
        byDistance.clear();
        for (int c = 0; c < problem.consumerCount(); ++c)
            byDistance.emplace_back(problem.distanceOf(c, f), c);
        std::partial_sort(byDistance.begin(), byDistance.begin() + reach, byDistance.end());
        for (int rank = 0; rank < reach; ++rank) {
            (*nearest)[static_cast<std::size_t>(f) * reach + rank] = byDistance[rank].second;
        }
    }
    return nearest;
}

// Per consumer, the `keep` nearest facilities in ascending distance
// (flattened consumerIndex * keep + rank): where CloseFacilityMove and the add
// step look for a new home for an evicted consumer. `keep` is at most
// facilityCount().
inline std::shared_ptr<std::vector<int>> buildFacilityPreference(
        const FacilityLocationProblem& problem, int keep) {
    auto preference = std::make_shared<std::vector<int>>(
            static_cast<std::size_t>(problem.consumerCount()) * keep);
    std::vector<std::pair<std::int64_t, int>> byDistance;
    byDistance.reserve(problem.facilities.size());
    for (int c = 0; c < problem.consumerCount(); ++c) {
        byDistance.clear();
        for (int f = 0; f < problem.facilityCount(); ++f)
            byDistance.emplace_back(problem.distanceOf(c, f), f);
        std::partial_sort(byDistance.begin(), byDistance.begin() + keep, byDistance.end());
        for (int rank = 0; rank < keep; ++rank) {
            (*preference)[static_cast<std::size_t>(c) * keep + rank] = byDistance[rank].second;
        }
    }
    return preference;
}

// How many consumers the pull step looks at around a facility: enough for a
// facility to fill itself from, eight times its even share, at least 64 (and
// at most every consumer). The problem has consumers and facilities.
inline int pullReach(const FacilityLocationProblem& problem) {
    return std::min(problem.consumerCount(),
                    std::max(64, 8 * problem.consumerCount() / problem.facilityCount()));
}

// A reassignment planned off the editor. load() takes the census of the
// current assignment; place(), addToNearest() and pull() change the plan
// only; commit() writes what changed to the editor in one batch, and undo()
// puts it back. Its vectors are reused from one move to the next (no
// allocation per move once they have grown).
class FacilityPlan {
public:
    // The census: every consumer where it is now, a facility open when it
    // serves somebody, and its load. Forgets what the last plan touched.
    void load(const FacilityLocationProblem& problem) {
        const int facilityCount = problem.facilityCount();
        const int consumerCount = problem.consumerCount();
        open_.assign(facilityCount, 0);
        load_.assign(facilityCount, 0);
        plan_.resize(consumerCount);
        touched_.clear();
        for (int c = 0; c < consumerCount; ++c) {
            const Consumer& consumer = problem.consumers[c];
            plan_[c] = consumer.facility;
            if (consumer.facility >= 0) {
                open_[consumer.facility] = 1;
                load_[consumer.facility] += consumer.demand;
            }
        }
    }

    bool isOpen(int facility) const { return open_[facility] != 0; }
    std::int64_t loadOf(int facility) const { return load_[facility]; }
    // Where the plan puts the consumer (-1: nowhere, inside a ruin).
    int facilityOf(int consumerIndex) const { return plan_[consumerIndex]; }

    // Opens a facility in the plan (it takes consumers from now on).
    void open(int facility) { open_[facility] = 1; }
    // Closes a facility in the plan: it counts as empty, and a consumer
    // leaving it gives no load back. Its consumers stay until placed.
    void close(int facility) {
        open_[facility] = 0;
        load_[facility] = 0;
    }

    bool fits(const FacilityLocationProblem& problem, int facility, std::int64_t demand) const {
        return load_[facility] + demand <= problem.facilities[facility].capacity;
    }

    // Moves the consumer in the plan.
    void place(const FacilityLocationProblem& problem, int consumerIndex, int facility) {
        const std::int64_t demand = problem.consumers[consumerIndex].demand;
        const int from = plan_[consumerIndex];
        if (from >= 0 && open_[from]) load_[from] -= demand;
        load_[facility] += demand;
        plan_[consumerIndex] = facility;
        touched_.push_back(consumerIndex);
    }

    // The add step's choice: the nearest facility with room for the consumer,
    // among the open ones of its shortlist (`order`, `keep` facilities in
    // ascending distance) and `opened`; -1 when none has room.
    int nearestWithRoom(const FacilityLocationProblem& problem, const int* order, int keep,
                        int consumerIndex, int opened) const {
        const std::int64_t demand = problem.consumers[consumerIndex].demand;
        // The shortlist is in ascending distance: its first open facility
        // with room is its nearest one.
        int listed = -1;
        for (int rank = 0; rank < keep && listed < 0; ++rank) {
            const int f = order[rank];
            if (open_[f] && fits(problem, f, demand)) listed = f;
        }
        if (!fits(problem, opened, demand)) return listed;
        if (listed < 0) return opened;
        return problem.distanceOf(consumerIndex, listed) < problem.distanceOf(consumerIndex, opened)
                       ? listed
                       : opened;
    }

    // The add step: the consumer goes to nearestWithRoom (`preference` as
    // buildFacilityPreference gives it). False, and nothing placed, when no
    // facility has room.
    bool addToNearest(const FacilityLocationProblem& problem, const std::vector<int>& preference,
                      int keep, int consumerIndex, int opened) {
        const int* order = preference.data() + static_cast<std::size_t>(consumerIndex) * keep;
        const int target = nearestWithRoom(problem, order, keep, consumerIndex, opened);
        if (target < 0) return false;
        place(problem, consumerIndex, target);
        return true;
    }

    // The pull step: a facility that has room takes the consumers that are
    // nearer to it than to the facility they are at, nearest first, while it
    // has room. `firstTaker` takes first; then, for `rounds` rounds in all,
    // the facilities that gave consumers away in the round before.
    // `nearest` and `reach` as buildNearestConsumers gives them. A consumer
    // that is nowhere (inside a ruin) is left alone.
    void pull(const FacilityLocationProblem& problem, const std::vector<int>& nearest, int reach,
              int firstTaker, int rounds) {
        takers_.assign(1, firstTaker);
        for (int round = 0; round < rounds && !takers_.empty(); ++round) {
            givers_.clear();
            for (int taker : takers_) {
                const int* near = nearest.data() + static_cast<std::size_t>(taker) * reach;
                for (int rank = 0; rank < reach; ++rank) {
                    const int c = near[rank];
                    const int from = plan_[c];
                    if (from == taker || from < 0) continue;
                    if (load_[taker] + problem.consumers[c].demand >
                        problem.facilities[taker].capacity)
                        continue;
                    if (problem.distanceOf(c, taker) >= problem.distanceOf(c, from)) continue;
                    place(problem, c, taker);
                    if (std::find(givers_.begin(), givers_.end(), from) == givers_.end())
                        givers_.push_back(from);
                }
            }
            takers_.swap(givers_);
        }
    }

    // Writes the consumers whose facility the plan changed to the editor, in
    // one batch, each also into `entities`; remembers them for undo().
    void commit(optimaru::Editor<FacilityLocationProblem>& editor, std::vector<int>& entities) {
        const FacilityLocationProblem& problem = editor.solution();
        moved_.clear();
        editor.begin_batch();
        for (int c : touched_) {
            const int from = problem.consumers[c].facility;
            if (from == plan_[c]) continue;  // back where it was, or already moved
            moved_.push_back({c, from});
            editor.assign(c, plan_[c]);
            entities.push_back(c);
        }
        editor.end_batch();
    }

    // Puts back what the last commit() changed.
    void undo(optimaru::Editor<FacilityLocationProblem>& editor) const {
        editor.begin_batch();
        for (const std::pair<int, int>& move : moved_) editor.assign(move.first, move.second);
        editor.end_batch();
    }

    // Whether the plan moved anybody (some may be back where they were).
    bool touchedAny() const { return !touched_.empty(); }
    // Whether the last commit() changed anything.
    bool committedAny() const { return !moved_.empty(); }

private:
    std::vector<char> open_;          // per facility, as planned
    std::vector<std::int64_t> load_;  // per facility, as planned
    std::vector<int> plan_;           // per consumer: its facility after the move
    std::vector<int> touched_;        // consumers the plan moved (may repeat)
    std::vector<int> takers_;
    std::vector<int> givers_;
    std::vector<std::pair<int, int>> moved_;  // (consumer, facility before the move)
};

// The pull step on its own: open a closed facility, drawn uniformly, and let
// it take the consumers nearer to it than to their facility while it has
// room, then (kPullRounds rounds in all) the facilities that gave consumers
// away. No facility closes in this move: one empties only when the pull takes
// all its consumers. It is what neither CloseFacilityMove nor
// SwapFacilityMove does, a solution with one facility more; the acceptor
// judges the setup cost against the distance saved in one score evaluation.
// Off by default (Solver::Config::open_facility_moves).
//
// Cost per move: one O(consumers + facilities) census and `reach` consumers
// looked at for each facility that takes.
class OpenFacilityMove final : public optimaru::MoveOperator<FacilityLocationProblem> {
public:
    static constexpr int kPullRounds = 2;

    // `nearest` and `reach` as buildNearestConsumers gives them, reach >= 1.
    OpenFacilityMove(std::shared_ptr<std::vector<int>> nearest, int reach)
        : nearest_(std::move(nearest)), reach_(reach) {}

    const char* name() const override { return "openFacility"; }

    bool apply(optimaru::OperatorContext<FacilityLocationProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const FacilityLocationProblem& problem = ctx.editor.solution();
        plan_.load(problem);
        closed_.clear();
        for (int f = 0; f < problem.facilityCount(); ++f) {
            if (!plan_.isOpen(f)) closed_.push_back(f);
        }
        if (closed_.empty()) return false;  // nothing to open

        const int opened = closed_[rng() % closed_.size()];
        plan_.open(opened);
        plan_.pull(problem, *nearest_, reach_, opened, kPullRounds);
        if (!plan_.touchedAny()) return false;  // nobody is nearer to it
        plan_.commit(ctx.editor, entities);
        // The strict nearness test never pulls a consumer back to where it
        // was, so a touched plan changes something; this guards that.
        return plan_.committedAny();
    }

    void undo_last(optimaru::OperatorContext<FacilityLocationProblem>& ctx) override {
        plan_.undo(ctx.editor);
    }

private:
    std::shared_ptr<std::vector<int>> nearest_;
    int reach_;
    FacilityPlan plan_;
    std::vector<int> closed_;
};

}  // namespace fl

#endif  // FL_SEARCH_MOVES_FACILITY_PLAN_HPP
