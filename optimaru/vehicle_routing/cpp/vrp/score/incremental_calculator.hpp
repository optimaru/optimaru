#ifndef VRP_INCREMENTAL_CALCULATOR_HPP
#define VRP_INCREMENTAL_CALCULATOR_HPP

#include <cassert>
#include <cstdint>
#include <vector>

#include "optimaru/score/objective.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/time_segments.hpp"

namespace vrp {

// ---------------------------------------------------------------------------
// VehicleRoutingIncrementalScoreCalculator
// ---------------------------------------------------------------------------
// The vehicle-routing implementation of the engine's
// optimaru::Objective.
//
// Every one of the four core constraints decomposes per route, and so does
// the vehicle's own deadline, which is what makes this cheap: a move touches
// at most two lists, so a step costs O(route length) instead of O(instance).
//
//   hard   vehicleCapacityCost    -> overload_[v]
//   hard   maxEndTimeCost         -> lateness_[v]     (whole minutes)
//   hard   vehicleMaxEndTimeCost  -> vehicleLate_[v]  (seconds past
//                                    Vehicle::maxEndTime; 0 without one)
//   soft   travelTimeCost         -> driving_[v]      (seconds)
//   medium unassignedVisitsCost   -> unassignedMinutes_
//
// each weighted by its component's kDefaultWeight (vrp/constraints/*.hpp).
//
// The per-vehicle terms are re-derived for a touched vehicle list in one walk
// (arrival times propagate along the route, so they all fall out of the same
// pass; an idle vehicle ends at its departure time). The medium level belongs to the virtual
// unassigned-pool list — its contribution is just the service minutes of whatever sits in it.
//
// before_list_edit retracts the list's contribution while it still holds the
// OLD contents; after_list_edit inserts the NEW contents. The calculator
// reads the route lists directly and never the derived fields (vehicleIndex /
// arrivalTime), so it stays correct while the engine mutates lists mid-move;
// those are refreshed by ScoreCalculator afterwards. The full-recompute
// reference is ScoreCalculator::score, checked in the tests and under
// ScoreChecks::ScoreChecks::Full.
//
// NOTE (measured 2026-08-18, do not redo without new evidence): a
// suffix-recompute cache (per-vehicle walk states + route copy, resume the
// walk at the first position that differs from the cached contents) was
// implemented, proven bit-exact, and REJECTED — at this domain's route
// lengths (5-25 stops on CVRPLIB Set X) the compare/copy/state-write overhead
// exceeds the partial-walk savings: interleaved 6-seed A/B at 10s measured
// means +3.1pp (X-n491) / +1.1pp (X-n701) WORSE and 0 paired wins, with
// X-n289 bit-identical on all 6 seeds.
class VehicleRoutingIncrementalScoreCalculator final
    : public optimaru::Objective<VehicleRoutePlan> {
public:
    void rebuild(VehicleRoutePlan& solution) override;
    void before_list_edit(int listIndex) override;
    void after_list_edit(int listIndex) override;
    optimaru::Score score() override;

    // Move previews (see Objective). A candidate route is a
    // handful of pieces of existing lists. Every piece's load, service and
    // driving total is a difference of per-list prefix sums kept up to date
    // in after_list_edit(), so those terms cost O(1) per piece. Lateness is
    // not a prefix sum. On a plan where no visit ever waits for its window
    // to open, the sums settle it as "none" when the candidate route's
    // finish time stays under the earliest deadline of the lists it draws
    // from. Otherwise, and on a plan with waiting (time windows that open
    // after departure, where arrival times depend on the order), each piece
    // is one time-window segment (time_segments.hpp): O(1) per piece that is
    // on time, and a late piece is walked only until its arrival times rejoin
    // the ones it has now (incremental_calculator_timed.cpp). A piece whose
    // legs are in another profile than the vehicle's has the candidate route
    // written out and walked — O(route length), still one walk against the
    // several the apply/score/undo cycle costs. Every preview is served.
    //
    // Scope: this calculator and its previews cover the four core
    // terms (capacity, visit deadlines, unassigned visits, driving time) and
    // the vehicle's own deadline (Vehicle::maxEndTime, vehicleMaxEndTimeCost):
    // a candidate route's end follows from the same sums (no waiting) or
    // segments (timed) as its lateness. The other optional vehicle route
    // policies (maxTravelTime, maxRouteDuration, maxStops, minLoadRatio,
    // fixedCost, maxRouteRadiusMeters) are scored by the decomposed
    // constraint plugins, whose calculator previews a move by re-costing the
    // candidate routes per component (O(route) rather than O(1), always
    // served). Adding a term here means adding it to evaluateElements,
    // termsFromCache, previewRuns / preview_insert, the timed totals (falling
    // back to the walk when it is not a prefix sum) and the plugin together.
    bool preview_segment_move(int fromList, int start, int len, int toList, int insert_at,
                              optimaru::Score& out) override;
    bool preview_swap(int l1, int p1, int l2, int p2, optimaru::Score& out) override;
    bool preview_reverse(int list, int first, int last, optimaru::Score& out) override;
    bool preview_tail_swap(int l1, int c1, int l2, int c2, optimaru::Score& out) override;
    bool preview_exchange(int l1, int p1, int len1, int l2, int p2, int len2,
                          optimaru::Score& out) override;
    bool preview_insert(int list, int pos, int element, optimaru::Score& out) override;
    // Every kind above is served once the working solution is set.
    bool has_previews() const override { return previewsEnabled(); }
    // Scores nothing of a vehicle that lists_alike (domain.hpp) does not compare.
    bool alike_lists_score_alike() const override { return true; }

    // The hard / medium / soft view of the current state, for callers that want the
    // three levels without decoding the packed engine score.
    Score current_score() const;

private:
    // A contiguous run [begin, end) of one list, traversed forward or reversed.
    // (A detached element never appears as a piece: preview_insert scores it
    // as a direct delta instead.)
    struct Piece {
        int list;
        int begin;
        int end;
        bool reversed = false;
    };

    // Per-list prefix sums over its current elements. Index k holds the total
    // over the first k elements, so a run [i, j) is entry j minus entry i.
    struct ListCache {
        std::vector<std::int64_t> cumLoad;     // demand
        std::vector<std::int64_t> cumService;  // service seconds
        std::vector<std::int64_t> cumPenalty;  // unassigned penalty (pool term)
        // Driving along the list: cumDist[k] = drive into element k-1 (from
        // its predecessor, or from the start depot for k == 1), so the internal distance
        // of [i, j) is cumDist[j] - cumDist[i + 1]. cumRevDist is the same
        // for the reversed traversal: element k-1 -> element k-2.
        std::vector<std::int64_t> cumDist;
        std::vector<std::int64_t> cumRevDist;
        // Earliest deadline over the first k elements (prefixMinEnd[k]) and
        // over the elements from k on (suffixMinEnd[k]); entry n / entry 0 is
        // the list-wide minimum. A middle piece is scanned.
        std::vector<Seconds> prefixMinEnd;
        std::vector<Seconds> suffixMinEnd;
        // Lateness of the list as a vehicle route, valid while noWaiting_
        // (arrival times are then prefix sums too).
        std::int64_t lateness = 0;
    };

    // One list's proposed content as a short run of pieces. Fixed capacity
    // keeps a preview free of heap allocation: no move here needs more than
    // five pieces (an intra-route swap) and a split insert adds two.
    struct Run {
        static constexpr int kCapacity = 7;
        int list = -1;
        int count = 0;
        Piece pieces[kCapacity];

        void add(const Piece& piece) {
            assert(count < kCapacity);
            pieces[count++] = piece;
        }
        // Insert `piece` so that it starts at element `index` of the run,
        // splitting the piece that position falls in.
        void insert_at(int index, const Piece& piece);
    };

    void rebuildCache(int listIndex);
    bool previewRuns(const Run* runs, int runCount, optimaru::Score& out) const;
    bool mixesProfiles(const Run* runs, int runCount) const;
    // The exact O(route) path: materialize and walk. Used on a plan with
    // waiting and whenever the cached sums cannot rule lateness out.
    bool previewRunsByWalk(const Run* runs, int runCount, optimaru::Score& out) const;
    bool previewInsertByWalk(int list, int pos, int element, optimaru::Score& out) const;
    // The time-window segment path (incremental_calculator_timed.cpp): a
    // plan with waiting, and a candidate route of a plan without waiting
    // that may be late. Falls back to the walk where the segments do not
    // apply (a plan with several windows on a visit or with breaks, a piece
    // of another profile).
    bool previewRunsByTime(const Run* runs, int runCount, optimaru::Score& out) const;
    bool previewInsertByTime(int list, int pos, int element, optimaru::Score& out) const;
    // The four totals with the runs (or the inserted element) in, from the
    // prefix sums and the segments; false: the segments do not apply.
    struct Totals {
        std::int64_t overload = 0;
        std::int64_t lateness = 0;
        std::int64_t vehicleLate = 0;
        std::int64_t unassigned = 0;
        std::int64_t driving = 0;
    };
    bool timedRunTotals(const Run* runs, int runCount, Totals& out) const;
    bool timedInsertTotals(int list, int pos, int element, Totals& out) const;
    // When `vehicleIndex` driving `pieces` in order ends, and the late
    // minutes of its visits.
    TimedRoute timedRoute(int vehicleIndex, const Piece* pieces, int count) const;
    bool previewsEnabled() const { return plan_ != nullptr; }
    // Earliest deadline among the elements [begin, end) of a cached list.
    Seconds minEndOf(const ListCache& cache, const std::vector<int>& elements, std::size_t begin,
                     std::size_t end) const;
    // The profile a list's cached legs are in: its vehicle's, the first for the pool.
    int profileOf(int list) const {
        return list >= vehicleCount_ ? 0
                                     : plan_->vehicles[static_cast<std::size_t>(list)].profileIndex;
    }
    const std::vector<int>& elementsOf(int list) const {
        return list >= vehicleCount_ ? plan_->unassignedVisitIndices
                                     : plan_->vehicles[static_cast<std::size_t>(list)].visitIndices;
    }
    int list_size(int list) const { return static_cast<int>(elementsOf(list).size()); }

    // Per-vehicle terms, all derived in one walk of the route.
    struct RouteTerms {
        std::int64_t overload = 0;     // hard: max(0, demand - capacity)
        std::int64_t lateness = 0;     // hard: whole minutes past the visits' maxEndTime
        std::int64_t vehicleLate = 0;  // hard: seconds the route ends past Vehicle::maxEndTime
        std::int64_t driving = 0;      // soft: seconds, start -> visits (-> end depot)
    };

    RouteTerms evaluateRoute(int vehicleIndex) const;
    // The same walk over an arbitrary visit sequence (a previewed route).
    RouteTerms evaluateElements(int vehicleIndex, const std::vector<int>& elements) const;

    RouteTerms termsFromCache(int vehicleIndex) const;
    // vehicleMaxEndTimeCost's raw cost of a route of `vehicleIndex` that ends
    // at `end`: the seconds past its maxEndTime, 0 when it has none.
    std::int64_t vehicleLateAt(int vehicleIndex, Seconds end) const {
        const Seconds limit = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].maxEndTime;
        return limit > 0 && end > limit ? end - limit : 0;
    }
    // The same for the vehicle left idle: its route ends at its departure.
    std::int64_t idleVehicleLate(int vehicleIndex) const {
        return vehicleLateAt(vehicleIndex,
                             plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].departureTime);
    }
    std::int64_t unassignedMinutes() const;

    // Ceil of a positive second-count to whole minutes, matching
    // Visit.roundDurationToNextOrEqualMinutes.
    static std::int64_t ceilToMinutes(Seconds seconds) {
        return seconds <= 0 ? 0 : (seconds + 59) / 60;
    }

    VehicleRoutePlan* plan_ = nullptr;
    int vehicleCount_ = 0;

    std::vector<RouteTerms> terms_;  // per vehicle
    std::vector<ListCache> caches_;  // per list (vehicles, then the pool)
    // No visit's window opens after any vehicle leaves, so arrival is always
    // the service start and finish times follow from distances alone: the
    // prefix sums alone then settle a candidate route that finishes before
    // its earliest deadline as on time.
    bool noWaiting_ = false;
    // Every vehicle drives on one matrix, so the cached legs fit every route.
    bool oneProfile_ = true;
    mutable std::vector<int> walkScratch_;  // waiting-plan previews: the candidate route

    // Running totals, all >= 0 (they are penalties; the score negates them).
    std::int64_t overloadTotal_ = 0;
    std::int64_t latenessTotal_ = 0;
    std::int64_t vehicleLateTotal_ = 0;
    std::int64_t drivingTotal_ = 0;
    std::int64_t unassignedTotal_ = 0;

    // One window per visit and no breaks (the plans this calculator scores
    // have none): the prefix-sum caches are kept with waiting too, and a
    // candidate route's lateness comes from time-window segments. With
    // neither this nor noWaiting_, the previews walk the candidate route.
    bool timed_ = false;
    // Per list on a timed_ plan: its time-window segments and schedule, built
    // on first use after a change. Empty until the first preview that needs
    // them. Built by const previews: a calculator serves one search thread.
    mutable std::vector<ListTimes> times_;
};

}  // namespace vrp

#endif  // VRP_INCREMENTAL_CALCULATOR_HPP
