// The time-window segment previews of VehicleRoutingIncrementalScoreCalculator:
// a plan with waiting, and a candidate route of a plan without waiting that
// may be late. A file of their own, so that the common path of a plan
// without waiting (incremental_calculator.cpp) compiles as it did before.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "vrp/model/time_segments.hpp"
#include "vrp/score/incremental_calculator.hpp"

namespace vrp {

TimedRoute VehicleRoutingIncrementalScoreCalculator::timedRoute(int vehicleIndex,
                                                                const Piece* pieces,
                                                                int count) const {
    if (times_.empty()) times_.resize(static_cast<std::size_t>(vehicleCount_) + 1);
    struct Lists {
        const VehicleRoutingIncrementalScoreCalculator* self;
        const std::vector<int>& elements(int list) const { return self->elementsOf(list); }
        ListTimes& times(int list) const { return self->times_[static_cast<std::size_t>(list)]; }
        const Matrix& legs(int list) const {
            return self->plan_->durationMatrices[static_cast<std::size_t>(self->profileOf(list))];
        }
    } lists{this};
    return timeRoute(*plan_, vehicleIndex, pieces, count, /*withLateness=*/true, lists);
}

// previewRuns() with each route's lateness and end from the segments of its
// pieces; load, service and driving from the prefix sums as there.
bool VehicleRoutingIncrementalScoreCalculator::timedRunTotals(const Run* runs, int runCount,
                                                              Totals& out) const {
    if (!timed_ || (!oneProfile_ && mixesProfiles(runs, runCount))) return false;
    out = Totals{overloadTotal_, latenessTotal_, vehicleLateTotal_, unassignedTotal_,
                 drivingTotal_};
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
            out.unassigned += penalty - caches_[static_cast<std::size_t>(list)].cumPenalty.back();
            continue;
        }
        const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(list)];
        const RouteTerms& old = terms_[static_cast<std::size_t>(list)];
        out.overload -= old.overload;
        out.lateness -= old.lateness;
        out.vehicleLate -= old.vehicleLate;
        out.driving -= old.driving;

        std::int64_t load = 0, drive = 0;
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
            const TimedRoute route = timedRoute(list, run.pieces, run.count);
            out.lateness += route.lateMinutes;
            out.vehicleLate += vehicleLateAt(list, route.end);
            drive += vehicle.endLeg(matrix, previousLocation);
            if (load > vehicle.capacity) out.overload += load - vehicle.capacity;
            out.driving += drive;
        } else {
            out.vehicleLate += idleVehicleLate(list);
        }
    }
    return true;
}

// preview_insert() with the route's lateness and end from the segments of its
// two halves and the visit.
bool VehicleRoutingIncrementalScoreCalculator::timedInsertTotals(int list, int pos, int element,
                                                                 Totals& out) const {
    if (!timed_) return false;
    const Visit& visit = plan_->visits[static_cast<std::size_t>(element)];
    const Vehicle& vehicle = plan_->vehicles[static_cast<std::size_t>(list)];
    const std::vector<int>& elements = vehicle.visitIndices;
    const ListCache& c = caches_[static_cast<std::size_t>(list)];
    const std::size_t size = elements.size();
    const std::size_t at = static_cast<std::size_t>(pos);
    auto locationOf = [&](std::size_t k) {
        return plan_->visits[static_cast<std::size_t>(elements[k])].locationIndex;
    };
    const Matrix& matrix = plan_->durationsOf(vehicle);
    auto leg = [&](int from, int to) {
        return matrix[static_cast<std::size_t>(from)][static_cast<std::size_t>(to)];
    };
    const int previousLocation = at == 0 ? vehicle.startLocationIndex : locationOf(at - 1);
    std::int64_t drive = c.cumDist[size] + leg(previousLocation, visit.locationIndex);
    int lastLocation = visit.locationIndex;
    if (at < size) {
        const int nextLocation = locationOf(at);
        drive += leg(visit.locationIndex, nextLocation) - leg(previousLocation, nextLocation);
        lastLocation = locationOf(size - 1);
    }
    drive += vehicle.endLeg(matrix, lastLocation);
    const std::int64_t load = c.cumLoad[size] + visit.demand;
    const Piece pieces[3] = {{list, 0, pos, false},
                             {-1, element, element + 1, false},
                             {list, pos, static_cast<int>(size), false}};
    const RouteTerms& old = terms_[static_cast<std::size_t>(list)];
    out.overload =
            overloadTotal_ - old.overload + std::max<std::int64_t>(0, load - vehicle.capacity);
    const TimedRoute route = timedRoute(list, pieces, 3);
    out.lateness = latenessTotal_ - old.lateness + route.lateMinutes;
    out.vehicleLate = vehicleLateTotal_ - old.vehicleLate + vehicleLateAt(list, route.end);
    out.unassigned = unassignedTotal_;
    out.driving = drivingTotal_ - old.driving + drive;
    return true;
}

}  // namespace vrp
