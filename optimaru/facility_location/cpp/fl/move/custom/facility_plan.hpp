#ifndef FL_MOVE_CUSTOM_FACILITY_PLAN_HPP
#define FL_MOVE_CUSTOM_FACILITY_PLAN_HPP

// What the facility moves stand on, in a header so that a move of a build's own
// (docs/build-extensions.md, "A build's own moves") can use it as the use case's moves do:
//   - buildFacilityPreference and buildNearestConsumers, the two distance-ordered
//     shortlists (per consumer its nearest facilities, per facility its nearest
//     consumers);
//   - FacilityPlan, a reassignment planned off the editor: its census, the add step
//     (a consumer to its nearest facility with room), the pull step (a facility
//     with room takes the consumers nearer to it) and the settle step (consumers move
//     and trade places while the distance falls), handed over as the changes it makes.
// The moves are in headers of their own beside this one: OpenFacilityMove
// (open_facility_move.hpp) is the pull step on its own: open a closed facility and let
// it take the consumers nearer to it (Solver::Config::open_facility_moves, off by
// default); SwapFacilityMove (swap_facility_move.hpp) is the census, the add step for
// the consumers of the facility it closes and the pull step from the one it opens;
// ResiteFacilitiesMove (resite_facilities_move.hpp) opens and closes up to two
// facilities each and uses all three steps.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"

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
// only; propose() lists what changed. Its vectors are reused from one move to the next (no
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
        for (int c : touched_) isTouched_[c] = 0;
        touched_.clear();
        isTouched_.resize(consumerCount, 0);
        // Through locals: a store in the loop could otherwise change a member
        // for all the compiler knows, and each would be read again every time.
        std::int64_t smallest = std::numeric_limits<std::int64_t>::max();
        const Consumer* const consumers = problem.consumers.data();
        int* const plan = plan_.data();
        std::int64_t* const load = load_.data();
        char* const open = open_.data();
        for (int c = 0; c < consumerCount; ++c) {
            const int facility = consumers[c].facility;
            const std::int64_t demand = consumers[c].demand;
            plan[c] = facility;
            smallest = std::min(smallest, demand);
            if (facility >= 0) {
                open[facility] = 1;
                load[facility] += demand;
            }
        }
        smallestDemand_ = smallest;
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
        if (!isTouched_[consumerIndex]) {
            isTouched_[consumerIndex] = 1;
            touched_.push_back(consumerIndex);
        }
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
                const std::int64_t capacity = problem.facilities[taker].capacity;
                std::int64_t room = capacity - load_[taker];
                // No consumer at all fits below the smallest demand.
                for (int rank = 0; rank < reach && room >= smallestDemand_; ++rank) {
                    const int c = near[rank];
                    const int from = plan_[c];
                    if (from == taker || from < 0) continue;
                    if (problem.consumers[c].demand > room) continue;
                    if (problem.distanceOf(c, taker) >= problem.distanceOf(c, from)) continue;
                    place(problem, c, taker);
                    room = capacity - load_[taker];
                    if (std::find(givers_.begin(), givers_.end(), from) == givers_.end())
                        givers_.push_back(from);
                }
            }
            takers_.swap(givers_);
        }
    }

    // The settle step: who goes where around the facilities the plan touched,
    // improved until nothing here shortens the weighted distance, or `limit`
    // improvements were made. A consumer goes to a nearer open facility of its
    // shortlist with room; into a full one it goes when a member there makes
    // place, by taking the consumer's old place or by going to the nearest
    // other facility with room. Every improvement keeps the capacities.
    // `preference` and `keep` as buildFacilityPreference gives them.
    void settle(const FacilityLocationProblem& problem, const std::vector<int>& preference,
                int keep, int limit) {
        listMembers(problem);
        queued_.assign(open_.size(), 0);
        queue_.clear();
        for (int c : touched_) {
            enqueue(plan_[c]);
            enqueue(problem.consumers[c].facility);
        }
        for (std::size_t next = 0; next < queue_.size(); ++next) {
            const int home = queue_[next];
            queued_[home] = 0;
            for (std::size_t i = 0; i < members_[home].size();) {
                const int c = members_[home][i];
                const Improvement found = bestImprovement(problem, preference, keep, c);
                if (found.to < 0) {
                    ++i;
                    continue;
                }
                if (limit-- <= 0) return;
                if (found.leaving >= 0) relocate(problem, found.leaving, found.leavingTo);
                relocate(problem, c, found.to);  // another member is at i now
            }
        }
    }

    // The consumers whose facility the plan changed, with the new one, in the
    // order they were first placed.
    void propose(const FacilityLocationProblem& problem,
                 std::vector<optimaru::EntityChange>& changes) const {
        for (int c : touched_) {
            if (problem.consumers[c].facility != plan_[c]) changes.push_back({c, plan_[c]});
        }
    }

private:
    // What settle() found for a consumer: its new facility (-1: nothing) and,
    // when that one is full, the member that leaves it and where to.
    struct Improvement {
        int to = -1;
        int leaving = -1;
        int leavingTo = -1;
    };

    void listMembers(const FacilityLocationProblem& problem) {
        members_.resize(open_.size());
        for (std::vector<int>& members : members_) members.clear();
        for (int c = 0; c < problem.consumerCount(); ++c) {
            if (plan_[c] >= 0) members_[plan_[c]].push_back(c);
        }
    }

    void enqueue(int facility) {
        if (facility < 0 || !open_[facility] || queued_[facility]) return;
        queued_[facility] = 1;
        queue_.push_back(facility);
    }

    // place(), with the member lists and the queue kept.
    void relocate(const FacilityLocationProblem& problem, int consumerIndex, int facility) {
        const int from = plan_[consumerIndex];
        std::vector<int>& members = members_[from];
        *std::find(members.begin(), members.end(), consumerIndex) = members.back();
        members.pop_back();
        members_[facility].push_back(consumerIndex);
        place(problem, consumerIndex, facility);
        enqueue(from);
        enqueue(facility);
    }

    Improvement bestImprovement(const FacilityLocationProblem& problem,
                                const std::vector<int>& preference, int keep,
                                int consumerIndex) const {
        const int home = plan_[consumerIndex];
        const std::int64_t here = problem.weightedDistanceOf(consumerIndex, home);
        const std::int64_t demand = problem.consumers[consumerIndex].demand;
        const int* order = preference.data() + static_cast<std::size_t>(consumerIndex) * keep;
        std::int64_t best = 0;
        Improvement found;
        for (int rank = 0; rank < keep && order[rank] != home; ++rank) {
            const int f = order[rank];
            if (!open_[f]) continue;
            const std::int64_t gain = here - problem.weightedDistanceOf(consumerIndex, f);
            // Whoever makes place there is best where it is, or near enough
            // that a trade is found from its side.
            if (gain <= best) continue;
            if (fits(problem, f, demand)) {
                best = gain;
                found = {f, -1, -1};
                continue;
            }
            for (int member : members_[f]) {
                const std::int64_t freed = problem.consumers[member].demand;
                if (!fits(problem, f, demand - freed)) continue;
                const std::int64_t there = gain + problem.weightedDistanceOf(member, f);
                if (fits(problem, home, freed - demand)) {
                    const std::int64_t trade = there - problem.weightedDistanceOf(member, home);
                    if (trade > best) {
                        best = trade;
                        found = {f, member, home};
                    }
                }
                const int* away = preference.data() + static_cast<std::size_t>(member) * keep;
                for (int k = 0; k < keep; ++k) {
                    const int third = away[k];
                    if (third == f || third == home || !open_[third]) continue;
                    if (!fits(problem, third, freed)) continue;
                    const std::int64_t shift = there - problem.weightedDistanceOf(member, third);
                    if (shift > best) {
                        best = shift;
                        found = {f, member, third};
                    }
                    break;  // the nearest with room
                }
            }
        }
        return found;
    }

    std::vector<char> open_;           // per facility, as planned
    std::vector<std::int64_t> load_;   // per facility, as planned
    std::int64_t smallestDemand_ = 0;  // over every consumer
    std::vector<int> plan_;            // per consumer: its facility after the move
    std::vector<int> touched_;         // consumers the plan moved, each once
    std::vector<char> isTouched_;      // per consumer
    std::vector<int> takers_;
    std::vector<int> givers_;
    // settle(): the members per facility, and the facilities to look at.
    std::vector<std::vector<int>> members_;
    std::vector<int> queue_;
    std::vector<char> queued_;  // per facility: waiting in queue_
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_FACILITY_PLAN_HPP
