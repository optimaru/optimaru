#ifndef FL_MOVE_CUSTOM_FACILITY_PLAN_HPP
#define FL_MOVE_CUSTOM_FACILITY_PLAN_HPP

// What the facility moves share: the lists of nearest facilities and consumers, and FacilityPlan,
// which plans a reassignment before it is made. In a header of its own, so that a move of a build's
// own can use it too (docs/build-extensions.md).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/model/domain.hpp"
#include "optimaru/move/custom/batch_move.hpp"

namespace fl {

// The `reach` nearest consumers per facility, ascending (facilityIndex * reach + rank). In meters,
// without distance_weight: the weight scales a cost and says nothing about where a consumer is.
// `reach` is at most consumerCount().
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

// The `keep` nearest facilities per consumer, ascending (consumerIndex * keep + rank). `keep` is at
// most facilityCount().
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

// The two lists above for the moves of one solve, each built when it is first asked for.
class NearestLists {
public:
    using List = std::shared_ptr<std::vector<int>>;

    explicit NearestLists(const FacilityLocationProblem& problem) : problem_(&problem) {}

    List facilities(int keep) { return listed(facilities_, keep, buildFacilityPreference); }
    List consumers(int reach) { return listed(consumers_, reach, buildNearestConsumers); }

private:
    template <typename Build>
    List listed(std::map<int, List>& lists, int length, Build build) {
        List& list = lists[length];
        if (!list) list = build(*problem_, length);
        return list;
    }

    const FacilityLocationProblem* problem_;
    std::map<int, List> facilities_;  // by length
    std::map<int, List> consumers_;
};

// How many consumers pull() looks at around a facility: eight times its even share, at least 64.
// The problem must have consumers and facilities.
inline int pullReach(const FacilityLocationProblem& problem) {
    return std::min(problem.consumerCount(),
                    std::max(64, 8 * problem.consumerCount() / problem.facilityCount()));
}

// A reassignment planned without changing the solution: load() reads the current assignment, the
// other steps change the plan, propose() lists what changed. The vectors are reused from move to
// move.
class FacilityPlan {
public:
    // Reads the current assignment and forgets the last plan. A facility is open when it serves
    // somebody.
    void load(const FacilityLocationProblem& problem) {
        const int facilityCount = problem.facilityCount();
        const int consumerCount = problem.consumerCount();
        open_.assign(facilityCount, 0);
        load_.assign(facilityCount, 0);
        plan_.resize(consumerCount);
        for (int c : touched_) isTouched_[c] = 0;
        touched_.clear();
        isTouched_.resize(consumerCount, 0);
        // Local pointers: through the members, the compiler would have to read each one again after
        // every store.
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
    // The planned facility (-1 = none, inside a ruin).
    int facilityOf(int consumerIndex) const { return plan_[consumerIndex]; }

    void open(int facility) { open_[facility] = 1; }
    // The facility counts as empty from now on. Its consumers stay until they are placed, and give
    // no load back.
    void close(int facility) {
        open_[facility] = 0;
        load_[facility] = 0;
    }

    bool fits(const FacilityLocationProblem& problem, int facility, std::int64_t demand) const {
        return load_[facility] + demand <= problem.facilities[facility].capacity;
    }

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

    // The nearest facility with room for the consumer, among the open ones of its list (`order`,
    // `keep` long) and `opened`; -1 when none has room.
    int nearestWithRoom(const FacilityLocationProblem& problem, const int* order, int keep,
                        int consumerIndex, int opened) const {
        const std::int64_t demand = problem.consumers[consumerIndex].demand;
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

    // Moves the consumer to nearestWithRoom(). False when no facility has room.
    bool addToNearest(const FacilityLocationProblem& problem, const std::vector<int>& preference,
                      int keep, int consumerIndex, int opened) {
        const int* order = preference.data() + static_cast<std::size_t>(consumerIndex) * keep;
        const int target = nearestWithRoom(problem, order, keep, consumerIndex, opened);
        if (target < 0) return false;
        place(problem, consumerIndex, target);
        return true;
    }

    // A facility with room takes the consumers that are nearer to it than to their own facility,
    // nearest first. `firstTaker` begins; in each further round (`rounds` in all) the facilities
    // that gave consumers away do the same. Ignores a consumer without a facility (inside a ruin).
    void pull(const FacilityLocationProblem& problem, const std::vector<int>& nearest, int reach,
              int firstTaker, int rounds) {
        takers_.assign(1, firstTaker);
        for (int round = 0; round < rounds && !takers_.empty(); ++round) {
            givers_.clear();
            for (int taker : takers_) {
                const int* near = nearest.data() + static_cast<std::size_t>(taker) * reach;
                const std::int64_t capacity = problem.facilities[taker].capacity;
                std::int64_t room = capacity - load_[taker];
                // Below the smallest demand nobody fits.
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

    // Improves who goes where around the facilities the plan touched, until the weighted distance
    // no longer falls or after `limit` improvements. A consumer goes to a nearer open facility of
    // its list with room. Into a full one it goes when a member there makes room, by taking its old
    // place or by going to the nearest other facility with room. Capacities hold throughout.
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

    // Lists the consumers whose facility the plan changed, in the order they were first placed.
    void propose(const FacilityLocationProblem& problem,
                 std::vector<optimaru::EntityChange>& changes) const {
        for (int c : touched_) {
            if (problem.consumers[c].facility != plan_[c]) changes.push_back({c, plan_[c]});
        }
    }

private:
    // A consumer's new facility (-1 = none) and, when that one is full, the member that leaves it
    // and where it goes.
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

    // place() that also updates the member lists and the queue.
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
            // A trade that gains only through the other member is found from its side.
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
    // For settle(): the members per facility and the queue of facilities to look at.
    std::vector<std::vector<int>> members_;
    std::vector<int> queue_;
    std::vector<char> queued_;  // per facility: waiting in queue_
};

}  // namespace fl

#endif  // FL_MOVE_CUSTOM_FACILITY_PLAN_HPP
