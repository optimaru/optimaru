#include "vrp/score/incremental_calculator.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "vrp/constraints/max_end_time_cost.hpp"
#include "vrp/constraints/travel_time_cost.hpp"
#include "vrp/constraints/unassigned_visits_cost.hpp"
#include "vrp/constraints/vehicle_capacity_cost.hpp"
#include "vrp/constraints/vehicle_max_end_time_cost.hpp"

namespace vrp {

namespace {

// The same constants the components and ScoreCalculator read (integral; see
// score_calculator.cpp).
constexpr auto kCapacityWeight = static_cast<std::int64_t>(VehicleCapacityCost::kDefaultWeight);
constexpr auto kTimeWindowWeight = static_cast<std::int64_t>(MaxEndTimeCost::kDefaultWeight);
constexpr auto kUnassignedWeight = static_cast<std::int64_t>(UnassignedVisitsCost::kDefaultWeight);
constexpr auto kTravelWeight = static_cast<std::int64_t>(TravelTimeCost::kDefaultWeight);
constexpr auto kVehicleEndWeight = static_cast<std::int64_t>(VehicleMaxEndTimeCost::kDefaultWeight);

// The Score of the five raw totals at those weights; every score and preview
// below goes through it.
inline Score weightedScore(std::int64_t overload, std::int64_t lateness, std::int64_t vehicleLate,
                           std::int64_t unassigned, std::int64_t driving) {
    return Score{-(kCapacityWeight * overload + kTimeWindowWeight * lateness +
                   kVehicleEndWeight * vehicleLate),
                 -kUnassignedWeight * unassigned, -kTravelWeight * driving};
}

}  // namespace

void VehicleRoutingIncrementalScoreCalculator::rebuild(VehicleRoutePlan& solution) {
    plan_ = &solution;
    vehicleCount_ = static_cast<int>(plan_->vehicles.size());
    oneProfile_ = plan_->durationMatrices.size() == 1;

    terms_.assign(static_cast<std::size_t>(vehicleCount_), RouteTerms{});
    caches_.assign(static_cast<std::size_t>(vehicleCount_) + 1, ListCache{});
    Seconds earliestDeparture = std::numeric_limits<Seconds>::max();
    for (const Vehicle& vehicle : plan_->vehicles)
        earliestDeparture = std::min(earliestDeparture, vehicle.departureTime);
    noWaiting_ = true;
    for (const Visit& visit : plan_->visits)
        noWaiting_ = noWaiting_ && visit.minStartTime <= earliestDeparture;
    timed_ = plan_->oneWindowEach && !plan_->hasBreaks();
    times_.clear();  // made on the first timed preview
    overloadTotal_ = 0;
    latenessTotal_ = 0;
    vehicleLateTotal_ = 0;
    drivingTotal_ = 0;

    for (int v = 0; v < vehicleCount_; ++v) {
        terms_[static_cast<std::size_t>(v)] = evaluateRoute(v);
        const RouteTerms& t = terms_[static_cast<std::size_t>(v)];
        overloadTotal_ += t.overload;
        latenessTotal_ += t.lateness;
        vehicleLateTotal_ += t.vehicleLate;
        drivingTotal_ += t.driving;
    }
    unassignedTotal_ = unassignedMinutes();
    for (int l = 0; l <= vehicleCount_; ++l) {
        if (noWaiting_ || timed_)
            rebuildCache(l);
        else
            caches_[static_cast<std::size_t>(l)] = ListCache{};
    }
}

void VehicleRoutingIncrementalScoreCalculator::before_list_edit(int listIndex) {
    if (listIndex >= vehicleCount_) {
        // The unassigned pool: its whole contribution is the medium penalty.
        unassignedTotal_ = 0;
        return;
    }
    const RouteTerms& t = terms_[static_cast<std::size_t>(listIndex)];
    overloadTotal_ -= t.overload;
    latenessTotal_ -= t.lateness;
    vehicleLateTotal_ -= t.vehicleLate;
    drivingTotal_ -= t.driving;
}

void VehicleRoutingIncrementalScoreCalculator::after_list_edit(int listIndex) {
    // The cache only serves previews; without them it would be pure overhead.
    if (noWaiting_ || timed_) rebuildCache(listIndex);
    if (listIndex >= vehicleCount_) {
        // The pool's penalty is the last prefix sum when the cache is live.
        unassignedTotal_ = noWaiting_ || timed_
                                   ? caches_[static_cast<std::size_t>(listIndex)].cumPenalty.back()
                                   : unassignedMinutes();
        return;
    }
    RouteTerms t = termsFromCache(listIndex);
    overloadTotal_ += t.overload;
    latenessTotal_ += t.lateness;
    vehicleLateTotal_ += t.vehicleLate;
    drivingTotal_ += t.driving;
    terms_[static_cast<std::size_t>(listIndex)] = t;
}

// One walk of the route derives every per-vehicle term: arrival times
// propagate forward, so capacity, lateness, the route's end and travel time
// come out together.
VehicleRoutingIncrementalScoreCalculator::RouteTerms
VehicleRoutingIncrementalScoreCalculator::evaluateRoute(int vehicleIndex) const {
    return evaluateElements(vehicleIndex,
                            plan_->vehicles[static_cast<std::size_t>(vehicleIndex)].visitIndices);
}

VehicleRoutingIncrementalScoreCalculator::RouteTerms
VehicleRoutingIncrementalScoreCalculator::evaluateElements(int vehicleIndex,
                                                           const std::vector<int>& elements) const {
    const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
    RouteTerms terms;
    if (elements.empty()) {
        terms.vehicleLate = idleVehicleLate(vehicleIndex);
        return terms;
    }

    std::int64_t totalDemand = 0;
    const Matrix& matrix = plan_->durationsOf(vehicle);
    Seconds previousDeparture = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;

    for (int visitIndex : elements) {
        const Visit& visit = plan_->visits[static_cast<std::size_t>(visitIndex)];
        totalDemand += visit.demand;

        const Seconds drive = matrix[static_cast<std::size_t>(previousLocation)]
                                    [static_cast<std::size_t>(visit.locationIndex)];
        terms.driving += drive;

        const Seconds arrival = previousDeparture + drive;
        // Lateness is measured from
        // arrivalTime, not from the (possibly later) service start.
        const Seconds serviceFinished = arrival + visit.serviceDuration;
        if (serviceFinished > visit.maxEndTime)
            terms.lateness += ceilToMinutes(serviceFinished - visit.maxEndTime);

        previousDeparture = std::max(arrival, visit.minStartTime) + visit.serviceDuration;
        previousLocation = visit.locationIndex;
    }
    const Seconds endLeg = vehicle.endLeg(matrix, previousLocation);
    terms.driving += endLeg;
    terms.vehicleLate = vehicleLateAt(vehicleIndex, previousDeparture + endLeg);

    if (totalDemand > vehicle.capacity) terms.overload = totalDemand - vehicle.capacity;
    return terms;
}

// The cache already holds the route's load, service and driving totals; the
// full walk is only needed when some visit can actually finish late.
VehicleRoutingIncrementalScoreCalculator::RouteTerms
VehicleRoutingIncrementalScoreCalculator::termsFromCache(int vehicleIndex) const {
    const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(vehicleIndex)];
    const ListCache& c = caches_[static_cast<std::size_t>(vehicleIndex)];
    const std::size_t size = vehicle.visitIndices.size();
    if (size == 0 || !noWaiting_)  // idle, or no cache without previews
        return evaluateRoute(vehicleIndex);
    RouteTerms terms;
    const int lastLocation =
            plan_->visits[static_cast<std::size_t>(vehicle.visitIndices[size - 1])].locationIndex;
    terms.driving = c.cumDist[size] + vehicle.endLeg(plan_->durationsOf(vehicle), lastLocation);
    terms.overload = std::max<std::int64_t>(0, c.cumLoad[size] - vehicle.capacity);
    terms.lateness = c.lateness;
    // No visit waits, so the route ends after its driving and service.
    terms.vehicleLate =
            vehicleLateAt(vehicleIndex, vehicle.departureTime + terms.driving + c.cumService[size]);
    return terms;
}

std::int64_t VehicleRoutingIncrementalScoreCalculator::unassignedMinutes() const {
    std::int64_t total = 0;
    for (int visitIndex : plan_->unassignedVisitIndices) {
        total += plan_->visits[static_cast<std::size_t>(visitIndex)].unassignedPenalty();
    }
    return total;
}

Score VehicleRoutingIncrementalScoreCalculator::current_score() const {
    return weightedScore(overloadTotal_, latenessTotal_, vehicleLateTotal_, unassignedTotal_,
                         drivingTotal_);
}

optimaru::Score VehicleRoutingIncrementalScoreCalculator::score() {
    return toEngineScore(current_score());
}

// ---------------------------------------------------------------------------
// Move previews
// ---------------------------------------------------------------------------

void VehicleRoutingIncrementalScoreCalculator::rebuildCache(int listIndex) {
    const bool pool = listIndex >= vehicleCount_;
    const std::vector<int>& elements =
            pool ? plan_->unassignedVisitIndices
                 : plan_->vehicles[static_cast<std::size_t>(listIndex)].visitIndices;
    ListCache& cache = caches_[static_cast<std::size_t>(listIndex)];
    const std::size_t n = elements.size();
    cache.cumLoad.assign(n + 1, 0);
    cache.cumService.assign(n + 1, 0);
    cache.cumPenalty.assign(n + 1, 0);
    cache.cumDist.assign(n + 1, 0);
    cache.cumRevDist.assign(n + 1, 0);
    cache.prefixMinEnd.assign(n + 1, std::numeric_limits<Seconds>::max());
    cache.suffixMinEnd.assign(n + 1, std::numeric_limits<Seconds>::max());
    cache.lateness = 0;
    if (!times_.empty()) times_[static_cast<std::size_t>(listIndex)].invalidate();
    const Seconds departure =
            pool ? 0 : plan_->vehicles[static_cast<std::size_t>(listIndex)].departureTime;
    int previousLocation =
            pool ? -1 : plan_->vehicles[static_cast<std::size_t>(listIndex)].startLocationIndex;
    const Matrix& matrix = plan_->durationMatrices[static_cast<std::size_t>(profileOf(listIndex))];
    for (std::size_t k = 0; k < n; ++k) {
        const Visit& visit = plan_->visits[static_cast<std::size_t>(elements[k])];
        cache.cumLoad[k + 1] = cache.cumLoad[k] + visit.demand;
        cache.cumService[k + 1] = cache.cumService[k] + visit.serviceDuration;
        cache.cumPenalty[k + 1] = cache.cumPenalty[k] + visit.unassignedPenalty();
        const auto here = static_cast<std::size_t>(visit.locationIndex);
        const auto before = static_cast<std::size_t>(previousLocation);
        cache.cumDist[k + 1] = cache.cumDist[k] + (previousLocation < 0 ? 0 : matrix[before][here]);
        cache.cumRevDist[k + 1] = cache.cumRevDist[k] + (k == 0 ? 0 : matrix[here][before]);
        cache.prefixMinEnd[k + 1] = std::min(cache.prefixMinEnd[k], visit.maxEndTime);
        if (!pool) {
            // No visit ever waits (noWaiting_), so arrival = departure +
            // driving so far + service so far: the same walk evaluateRoute
            // does, folded into the cache rebuild. On a timed_ plan where a
            // visit can wait this sum is not the route's lateness, and nothing
            // reads it: termsFromCache walks the route instead (evaluateRoute).
            const Seconds serviceFinished =
                    departure + cache.cumDist[k + 1] + cache.cumService[k + 1];
            if (serviceFinished > visit.maxEndTime)
                cache.lateness += ceilToMinutes(serviceFinished - visit.maxEndTime);
        }
        previousLocation = visit.locationIndex;
    }
    for (std::size_t k = n; k-- > 0;) {
        cache.suffixMinEnd[k] =
                std::min(cache.suffixMinEnd[k + 1],
                         plan_->visits[static_cast<std::size_t>(elements[k])].maxEndTime);
    }
}

Seconds VehicleRoutingIncrementalScoreCalculator::minEndOf(const ListCache& cache,
                                                           const std::vector<int>& elements,
                                                           std::size_t begin,
                                                           std::size_t end) const {
    if (begin == 0) return cache.prefixMinEnd[end];
    if (end == elements.size()) return cache.suffixMinEnd[begin];
    // A middle piece (an intra-route swap or Or-opt) is scanned: exact, and
    // bounded by the route length, which is what the move already costs to
    // apply when the preview declines.
    Seconds result = std::numeric_limits<Seconds>::max();
    for (std::size_t k = begin; k < end; ++k)
        result = std::min(result, plan_->visits[static_cast<std::size_t>(elements[k])].maxEndTime);
    return result;
}

void VehicleRoutingIncrementalScoreCalculator::Run::insert_at(int index, const Piece& piece) {
    // `index` counts elements across the run; split the piece it falls in.
    assert(count + 2 <= kCapacity);  // a split adds two pieces
    int offset = 0;
    for (int i = 0; i < count; ++i) {
        const int size = pieces[i].end - pieces[i].begin;
        if (index <= offset) {
            for (int j = count; j > i; --j) pieces[j] = pieces[j - 1];
            pieces[i] = piece;
            ++count;
            return;
        }
        if (index < offset + size) {
            const Piece head{pieces[i].list, pieces[i].begin, pieces[i].begin + (index - offset),
                             false};
            const Piece tail{pieces[i].list, head.end, pieces[i].end, false};
            for (int j = count + 1; j > i + 2; --j) pieces[j] = pieces[j - 2];
            pieces[i] = head;
            pieces[i + 1] = piece;
            pieces[i + 2] = tail;
            count += 2;
            return;
        }
        offset += size;
    }
    add(piece);
}

// A plan with waiting has no prefix-sum caches: write each run out as a visit
// sequence and walk it like evaluateRoute does. Always exact, never declines.
bool VehicleRoutingIncrementalScoreCalculator::previewRunsByWalk(const Run* runs, int runCount,
                                                                 optimaru::Score& out) const {
    std::int64_t overload = overloadTotal_;
    std::int64_t lateness = latenessTotal_;
    std::int64_t vehicleLate = vehicleLateTotal_;
    std::int64_t driving = drivingTotal_;
    std::int64_t unassigned = unassignedTotal_;
    for (int t = 0; t < runCount; ++t) {
        const Run& run = runs[t];
        walkScratch_.clear();
        for (int i = 0; i < run.count; ++i) {
            const Piece& piece = run.pieces[i];
            const std::vector<int>& elements = elementsOf(piece.list);
            if (piece.reversed) {
                for (int k = piece.end; k-- > piece.begin;)
                    walkScratch_.push_back(elements[static_cast<std::size_t>(k)]);
            } else {
                walkScratch_.insert(walkScratch_.end(), elements.begin() + piece.begin,
                                    elements.begin() + piece.end);
            }
        }
        if (run.list >= vehicleCount_) {
            std::int64_t penalty = 0;
            for (int visitIndex : walkScratch_)
                penalty += plan_->visits[static_cast<std::size_t>(visitIndex)].unassignedPenalty();
            unassigned += penalty - unassignedTotal_;
            continue;
        }
        const RouteTerms& old = terms_[static_cast<std::size_t>(run.list)];
        const RouteTerms fresh = evaluateElements(run.list, walkScratch_);
        overload += fresh.overload - old.overload;
        lateness += fresh.lateness - old.lateness;
        vehicleLate += fresh.vehicleLate - old.vehicleLate;
        driving += fresh.driving - old.driving;
    }
    out = toEngineScore(weightedScore(overload, lateness, vehicleLate, unassigned, driving));
    return true;
}

// Whether some run puts a piece of two visits or more into a vehicle of
// another profile than the piece's list: its cached legs are in the wrong
// matrix, so the run is walked instead.
bool VehicleRoutingIncrementalScoreCalculator::mixesProfiles(const Run* runs, int runCount) const {
    for (int t = 0; t < runCount; ++t) {
        const Run& run = runs[t];
        if (run.list >= vehicleCount_) continue;  // the pool reads penalties only
        const int profile = plan_->vehicles[static_cast<std::size_t>(run.list)].profileIndex;
        for (int i = 0; i < run.count; ++i) {
            const Piece& piece = run.pieces[i];
            if (piece.end - piece.begin >= 2 && profileOf(piece.list) != profile) return true;
        }
    }
    return false;
}

// Score the solution with each run's list replaced by the run's pieces.
bool VehicleRoutingIncrementalScoreCalculator::previewRuns(const Run* runs, int runCount,
                                                           optimaru::Score& out) const {
    if (!noWaiting_ || (!oneProfile_ && mixesProfiles(runs, runCount)))
        return previewRunsByTime(runs, runCount, out);
    std::int64_t overload = overloadTotal_;
    std::int64_t lateness = latenessTotal_;
    std::int64_t vehicleLate = vehicleLateTotal_;
    std::int64_t driving = drivingTotal_;
    std::int64_t unassigned = unassignedTotal_;
    for (int t = 0; t < runCount; ++t) {
        const Run& run = runs[t];
        const int list = run.list;
        if (list >= vehicleCount_) {
            // The pool: its whole contribution is the unassigned penalty.
            std::int64_t penalty = 0;
            for (int i = 0; i < run.count; ++i) {
                const Piece& piece = run.pieces[i];
                const ListCache& c = caches_[static_cast<std::size_t>(piece.list)];
                penalty += c.cumPenalty[static_cast<std::size_t>(piece.end)] -
                           c.cumPenalty[static_cast<std::size_t>(piece.begin)];
            }
            unassigned += penalty - caches_[static_cast<std::size_t>(list)].cumPenalty.back();
            continue;
        }
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(list)];
        const RouteTerms& old = terms_[static_cast<std::size_t>(list)];
        overload -= old.overload;
        lateness -= old.lateness;
        vehicleLate -= old.vehicleLate;
        driving -= old.driving;

        std::int64_t load = 0, service = 0, drive = 0;
        Seconds minMaxEnd = std::numeric_limits<Seconds>::max();
        const Matrix& matrix = plan_->durationsOf(vehicle);
        int previousLocation = vehicle.startLocationIndex;
        bool any = false;
        for (int i = 0; i < run.count; ++i) {
            const Piece& piece = run.pieces[i];
            if (piece.end <= piece.begin) continue;
            const ListCache& c = caches_[static_cast<std::size_t>(piece.list)];
            const std::vector<int>& elements = elementsOf(piece.list);
            const std::size_t b = static_cast<std::size_t>(piece.begin);
            const std::size_t e = static_cast<std::size_t>(piece.end);
            load += c.cumLoad[e] - c.cumLoad[b];
            service += c.cumService[e] - c.cumService[b];
            minMaxEnd = std::min(minMaxEnd, minEndOf(c, elements, b, e));
            const int firstElement = elements[piece.reversed ? e - 1 : b];
            const int lastElement = elements[piece.reversed ? b : e - 1];
            const int firstLocation =
                    plan_->visits[static_cast<std::size_t>(firstElement)].locationIndex;
            drive += matrix[static_cast<std::size_t>(previousLocation)]
                           [static_cast<std::size_t>(firstLocation)];
            drive += piece.reversed ? c.cumRevDist[e] - c.cumRevDist[b + 1]
                                    : c.cumDist[e] - c.cumDist[b + 1];
            previousLocation = plan_->visits[static_cast<std::size_t>(lastElement)].locationIndex;
            any = true;
        }
        if (any) {
            // Lateness is exact from the sums only as "none": every arrival +
            // service ends before the earliest deadline the route's visits
            // carry. Otherwise the candidate route is timed from time-window
            // segments, or walked (O(route), still exact), rather than the
            // preview declined.
            const Seconds finish = vehicle.departureTime + drive + service;
            if (finish > minMaxEnd) return previewRunsByTime(runs, runCount, out);
            const Seconds endLeg = vehicle.endLeg(matrix, previousLocation);
            drive += endLeg;
            if (load > vehicle.capacity) overload += load - vehicle.capacity;
            driving += drive;
            // No visit waits: the route ends at its finish plus the end leg.
            vehicleLate += vehicleLateAt(list, finish + endLeg);
        } else {
            vehicleLate += idleVehicleLate(list);
        }
    }
    out = toEngineScore(weightedScore(overload, lateness, vehicleLate, unassigned, driving));
    return true;
}

bool VehicleRoutingIncrementalScoreCalculator::preview_segment_move(int fromList, int start,
                                                                    int len, int toList,
                                                                    int insert_at,
                                                                    optimaru::Score& out) {
    if (!previewsEnabled() || len <= 0) return false;
    const int fromSize = list_size(fromList);
    const Piece segment{fromList, start, start + len, false};
    Run runs[2];
    runs[0].list = fromList;
    runs[0].add({fromList, 0, start, false});
    runs[0].add({fromList, start + len, fromSize, false});
    if (fromList == toList) {
        runs[0].insert_at(insert_at, segment);
        return previewRuns(runs, 1, out);
    }
    runs[1].list = toList;
    runs[1].add({toList, 0, insert_at, false});
    runs[1].add(segment);
    runs[1].add({toList, insert_at, list_size(toList), false});
    return previewRuns(runs, 2, out);
}

bool VehicleRoutingIncrementalScoreCalculator::preview_swap(int l1, int p1, int l2, int p2,
                                                            optimaru::Score& out) {
    if (!previewsEnabled()) return false;
    Run runs[2];
    if (l1 == l2) {
        if (p1 == p2) {
            out = score();
            return true;
        }
        const int a = std::min(p1, p2), b = std::max(p1, p2);
        runs[0].list = l1;
        runs[0].add({l1, 0, a, false});
        runs[0].add({l1, b, b + 1, false});
        runs[0].add({l1, a + 1, b, false});
        runs[0].add({l1, a, a + 1, false});
        runs[0].add({l1, b + 1, list_size(l1), false});
        return previewRuns(runs, 1, out);
    }
    runs[0].list = l1;
    runs[0].add({l1, 0, p1, false});
    runs[0].add({l2, p2, p2 + 1, false});
    runs[0].add({l1, p1 + 1, list_size(l1), false});
    runs[1].list = l2;
    runs[1].add({l2, 0, p2, false});
    runs[1].add({l1, p1, p1 + 1, false});
    runs[1].add({l2, p2 + 1, list_size(l2), false});
    return previewRuns(runs, 2, out);
}

bool VehicleRoutingIncrementalScoreCalculator::preview_reverse(int list, int first, int last,
                                                               optimaru::Score& out) {
    if (!previewsEnabled()) return false;
    Run run;
    run.list = list;
    run.add({list, 0, first, false});
    run.add({list, first, last + 1, true});
    run.add({list, last + 1, list_size(list), false});
    return previewRuns(&run, 1, out);
}

bool VehicleRoutingIncrementalScoreCalculator::preview_tail_swap(int l1, int c1, int l2, int c2,
                                                                 optimaru::Score& out) {
    if (!previewsEnabled()) return false;
    Run runs[2];
    runs[0].list = l1;
    runs[0].add({l1, 0, c1, false});
    runs[0].add({l2, c2, list_size(l2), false});
    runs[1].list = l2;
    runs[1].add({l2, 0, c2, false});
    runs[1].add({l1, c1, list_size(l1), false});
    return previewRuns(runs, 2, out);
}

bool VehicleRoutingIncrementalScoreCalculator::preview_exchange(int l1, int p1, int len1, int l2,
                                                                int p2, int len2,
                                                                optimaru::Score& out) {
    if (!previewsEnabled()) return false;
    Run runs[2];
    runs[0].list = l1;
    runs[0].add({l1, 0, p1, false});
    runs[0].add({l2, p2, p2 + len2, false});
    runs[0].add({l1, p1 + len1, list_size(l1), false});
    runs[1].list = l2;
    runs[1].add({l2, 0, p2, false});
    runs[1].add({l1, p1, p1 + len1, false});
    runs[1].add({l2, p2 + len2, list_size(l2), false});
    return previewRuns(runs, 2, out);
}

// Walk the route with the element in: the waiting-plan path and the fallback
// of the cached path when the candidate route may be late.
bool VehicleRoutingIncrementalScoreCalculator::previewInsertByWalk(int list, int pos, int element,
                                                                   optimaru::Score& out) const {
    walkScratch_ = plan_->vehicles[static_cast<std::size_t>(list)].visitIndices;
    walkScratch_.insert(walkScratch_.begin() + pos, element);
    const RouteTerms& old = terms_[static_cast<std::size_t>(list)];
    const RouteTerms fresh = evaluateElements(list, walkScratch_);
    out = toEngineScore(weightedScore(overloadTotal_ - old.overload + fresh.overload,
                                      latenessTotal_ - old.lateness + fresh.lateness,
                                      vehicleLateTotal_ - old.vehicleLate + fresh.vehicleLate,
                                      unassignedTotal_,
                                      drivingTotal_ - old.driving + fresh.driving));
    return true;
}

bool VehicleRoutingIncrementalScoreCalculator::preview_insert(int list, int pos, int element,
                                                              optimaru::Score& out) {
    if (!previewsEnabled()) return false;
    // The repair heuristics call this once per candidate slot, so it is the
    // hottest preview; a direct delta beats composing a three-piece run.
    const Visit& visit = plan_->visits[static_cast<std::size_t>(element)];
    if (list >= vehicleCount_) {
        out = toEngineScore(weightedScore(overloadTotal_, latenessTotal_, vehicleLateTotal_,
                                          unassignedTotal_ + visit.unassignedPenalty(),
                                          drivingTotal_));
        return true;
    }
    const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(list)];
    const std::vector<int>& elements = vehicle.visitIndices;
    if (!noWaiting_)  // waiting: lateness from time-window segments
        return previewInsertByTime(list, pos, element, out);
    const ListCache& c = caches_[static_cast<std::size_t>(list)];
    const std::size_t size = elements.size();
    const std::size_t at = static_cast<std::size_t>(pos);
    auto locationOf = [&](std::size_t k) {
        return plan_->visits[static_cast<std::size_t>(elements[k])].locationIndex;
    };
    const int previousLocation = at == 0 ? vehicle.startLocationIndex : locationOf(at - 1);
    const Matrix& matrix = plan_->durationsOf(vehicle);
    auto leg = [&](int from, int to) {
        return matrix[static_cast<std::size_t>(from)][static_cast<std::size_t>(to)];
    };

    std::int64_t drive = c.cumDist[size] + leg(previousLocation, visit.locationIndex);
    int lastLocation;
    if (at < size) {
        const int nextLocation = locationOf(at);
        drive += leg(visit.locationIndex, nextLocation) - leg(previousLocation, nextLocation);
        lastLocation = locationOf(size - 1);
    } else {
        lastLocation = visit.locationIndex;
    }
    const std::int64_t load = c.cumLoad[size] + visit.demand;
    const std::int64_t service = c.cumService[size] + visit.serviceDuration;
    const Seconds minMaxEnd = std::min(c.prefixMinEnd[size], visit.maxEndTime);
    const Seconds finish = vehicle.departureTime + drive + service;
    if (finish > minMaxEnd)  // may be late: time it
        return previewInsertByTime(list, pos, element, out);
    const Seconds endLeg = vehicle.endLeg(matrix, lastLocation);
    drive += endLeg;

    // The check above established the new route has no lateness, so the old
    // route's lateness (non-zero only for a non-metric matrix) goes too.
    const RouteTerms& old = terms_[static_cast<std::size_t>(list)];
    const std::int64_t overload =
            overloadTotal_ - old.overload + std::max<std::int64_t>(0, load - vehicle.capacity);
    const std::int64_t vehicleLate =
            vehicleLateTotal_ - old.vehicleLate + vehicleLateAt(list, finish + endLeg);
    out = toEngineScore(weightedScore(overload, latenessTotal_ - old.lateness, vehicleLate,
                                      unassignedTotal_, drivingTotal_ - old.driving + drive));
    return true;
}

bool VehicleRoutingIncrementalScoreCalculator::previewRunsByTime(const Run* runs, int runCount,
                                                                 optimaru::Score& out) const {
    Totals totals;
    if (!timedRunTotals(runs, runCount, totals)) return previewRunsByWalk(runs, runCount, out);
    out = toEngineScore(weightedScore(totals.overload, totals.lateness, totals.vehicleLate,
                                      totals.unassigned, totals.driving));
    return true;
}

bool VehicleRoutingIncrementalScoreCalculator::previewInsertByTime(int list, int pos, int element,
                                                                   optimaru::Score& out) const {
    Totals totals;
    if (!timedInsertTotals(list, pos, element, totals))
        return previewInsertByWalk(list, pos, element, out);
    out = toEngineScore(weightedScore(totals.overload, totals.lateness, totals.vehicleLate,
                                      totals.unassigned, totals.driving));
    return true;
}

}  // namespace vrp
