#ifndef VRP_MODEL_TIME_SEGMENTS_HPP
#define VRP_MODEL_TIME_SEGMENTS_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "vrp/model/domain.hpp"

namespace vrp {

// The schedule of a run of visits as a function of the arrival at its first visit, held in four
// numbers. The schedule of a route joined from runs of other routes then takes one join per run
// instead of a walk over its visits. After the time-window segments of Vidal, Crainic, Gendreau and
// Prins (2013), "A hybrid genetic algorithm with adaptive diversity management for a large class of
// vehicle routing problems with time-windows" (Computers & Operations Research 40(1)), for a plan
// without breaks whose visits have one window each:
//
//   startService = max(arrival, minStartTime)
//   departure    = startService + serviceDuration
//   late         = arrival + serviceDuration > maxEndTime
//
// Unlike in that paper, a late visit does not move the clock back. So lateness is not in the
// segment, only the latest arrival with which nothing on the run is late.
//
//   duration  driving between its visits plus their service times
//   release   the earliest it can be left, waits included: departure(t) =
//             max(t + duration, release)
//   latest    the latest arrival at its first visit with nothing late on it
//   reachable false when a wait inside the run makes a later visit late
//             whatever the arrival
//
// Joining run A, the leg c from A's last visit to B's first, and run B:
//
//   duration  = A.duration + c + B.duration
//   release   = max(A.release + c + B.duration, B.release)
//   latest    = min(A.latest, B.latest - A.duration - c)
//   reachable = A.reachable && B.reachable && A.release + c <= B.latest
//
// Integers, so the result is exact and does not depend on the grouping of the runs.
struct TimeSegment {
    Seconds duration = 0;
    Seconds release = std::numeric_limits<Seconds>::min() / 4;
    Seconds latest = std::numeric_limits<Seconds>::max() / 4;
    bool reachable = true;

    static TimeSegment of(const Visit& visit) {
        return TimeSegment{visit.serviceDuration, visit.minStartTime + visit.serviceDuration,
                           visit.maxEndTime - visit.serviceDuration, true};
    }

    // A, then the leg, then B.
    static TimeSegment join(const TimeSegment& a, Seconds leg, const TimeSegment& b) {
        return TimeSegment{a.duration + leg + b.duration,
                           std::max(a.release + leg + b.duration, b.release),
                           std::min(a.latest, b.latest - a.duration - leg),
                           a.reachable && b.reachable && a.release + leg <= b.latest};
    }

    Seconds departure(Seconds arrival) const { return std::max(arrival + duration, release); }
    // Nothing on the run is late when it is entered at `arrival`.
    bool onTime(Seconds arrival) const { return reachable && arrival <= latest; }
};

// The segment of every run [begin, end) of one visit sequence, from one join after an O(n log n)
// build. A disjoint sparse table: level h splits the sequence into blocks of 2^h positions and
// holds, for every position of a block, the segment from it to the block's middle (left half) or
// from the middle to it (right half). A longer run joins two entries on the level of the highest
// bit in which its first and last positions differ.
//
// Backward, position k is elements[n - 1 - k]; the legs are those of `drive` in that direction.
class TimeSegmentTable {
public:
    void build(const VehicleRoutePlan& plan, const std::vector<int>& elements, const Matrix& drive,
               bool backward) {
        const std::size_t n = elements.size();
        visits_.resize(n);
        legs_.assign(n, 0);
        for (std::size_t k = 0; k < n; ++k) {
            const std::size_t at = backward ? n - 1 - k : k;
            visits_[k] = &plan.visits[static_cast<std::size_t>(elements[at])];
            if (k > 0) {
                legs_[k] = drive[static_cast<std::size_t>(visits_[k - 1]->locationIndex)]
                                [static_cast<std::size_t>(visits_[k]->locationIndex)];
            }
        }
        // The runs from the first position and up to the last, read without a join: most pieces of
        // a candidate route are one of these.
        prefix_.resize(n);
        suffix_.resize(n);
        if (n > 0) {
            prefix_[0] = TimeSegment::of(*visits_[0]);
            for (std::size_t k = 1; k < n; ++k) {
                prefix_[k] =
                        TimeSegment::join(prefix_[k - 1], legs_[k], TimeSegment::of(*visits_[k]));
            }
            suffix_[n - 1] = TimeSegment::of(*visits_[n - 1]);
            for (std::size_t k = n - 1; k-- > 0;) {
                suffix_[k] = TimeSegment::join(TimeSegment::of(*visits_[k]), legs_[k + 1],
                                               suffix_[k + 1]);
            }
        }
        std::size_t levels = 1;
        while ((std::size_t{1} << levels) < n) ++levels;
        levels_.resize(levels + 1);
        for (std::size_t h = 1; h <= levels; ++h) {
            std::vector<TimeSegment>& level = levels_[h];
            level.resize(n);
            const std::size_t half = std::size_t{1} << (h - 1);
            for (std::size_t mid = half; mid < n; mid += 2 * half) {
                // Left half: [i, mid) for i = mid - 1 down to mid - half.
                TimeSegment run = TimeSegment::of(*visits_[mid - 1]);
                level[mid - 1] = run;
                for (std::size_t i = mid - 1; i-- > mid - half;) {
                    run = TimeSegment::join(TimeSegment::of(*visits_[i]), legs_[i + 1], run);
                    level[i] = run;
                }
                // Right half: [mid, j + 1) for j = mid up to mid + half - 1.
                run = TimeSegment::of(*visits_[mid]);
                level[mid] = run;
                for (std::size_t j = mid + 1; j < std::min(n, mid + half); ++j) {
                    run = TimeSegment::join(run, legs_[j], TimeSegment::of(*visits_[j]));
                    level[j] = run;
                }
            }
        }
        valid_ = true;
    }

    bool valid() const { return valid_; }
    void invalidate() { valid_ = false; }

    // The segment of positions [begin, end), end > begin.
    TimeSegment of(std::size_t begin, std::size_t end) const {
        const std::size_t last = end - 1;
        if (begin == 0) return prefix_[last];
        if (end == suffix_.size()) return suffix_[begin];
        if (begin == last) return TimeSegment::of(*visits_[begin]);
        std::size_t h = 1;
        while (((begin ^ last) >> h) != 0) ++h;
        const std::size_t mid = (last >> (h - 1)) << (h - 1);
        const std::vector<TimeSegment>& level = levels_[h];
        return TimeSegment::join(level[begin], legs_[mid], level[last]);
    }

private:
    std::vector<const Visit*> visits_;
    std::vector<Seconds> legs_;                     // legs_[k]: from position k - 1 to position k
    std::vector<std::vector<TimeSegment>> levels_;  // levels_[0] unused
    std::vector<TimeSegment> prefix_;               // prefix_[k]: positions [0, k]
    std::vector<TimeSegment> suffix_;               // suffix_[k]: positions [k, n)
    bool valid_ = false;
};

// The late minutes of a visit reached at `arrival`, rounded up (maxEndTimeCost for one window).
inline std::int64_t lateMinutesAt(const Visit& visit, Seconds arrival) {
    const Seconds over = arrival + visit.serviceDuration - visit.maxEndTime;
    return over > 0 ? (over + 59) / 60 : 0;
}

// Extra costs per late visit as functions of its late minutes (squared, exponential, a step ...),
// summed over a route. A curve is a function and the data it reads. It is asked only for late
// minutes >= 1.
struct LateCurves {
    static constexpr int kMax = 4;
    using Fn = std::int64_t (*)(std::int64_t lateMinutes, const void* data);
    int count = 0;
    Fn fn[kMax] = {};
    const void* data[kMax] = {};
    std::int64_t of(int curve, std::int64_t lateMinutes) const {
        return fn[curve](lateMinutes, data[curve]);
    }
};

// What timeRoute() needs of one list: the segment tables forward and reversed, and for a vehicle's
// list its present schedule: arrival and departure (leave) per position, the late minutes over the
// first k visits (cumLate[k]) and the same sum per lateness curve (cumCurve[c * cumLate.size() +
// k]). Each part is built by the first query that needs it after invalidate().
struct ListTimes {
    TimeSegmentTable forward;
    TimeSegmentTable backward;
    std::vector<Seconds> arrival;
    std::vector<Seconds> leave;
    std::vector<std::int64_t> cumLate;
    // Filled only when the schedule is built with the curves, so a caller that reads it must build
    // every schedule of these lists with them.
    std::vector<std::int64_t> cumCurve;
    bool scheduleValid = false;

    void invalidate() {
        forward.invalidate();
        backward.invalidate();
        scheduleValid = false;
    }
};

// When a candidate route ends (RouteSchedule::end) and its late minutes (raw maxEndTimeCost).
struct TimedRoute {
    Seconds end = 0;
    std::int64_t lateMinutes = 0;
};

// For a timeRoute() caller that wants the schedule only.
struct NoRouteSums {
    void visit(const Visit&, Seconds) const {}
    template <typename Piece>
    void run(const Piece&, std::size_t, std::size_t, Seconds, const Visit&, bool) const {}
    const LateCurves* curves() const { return nullptr; }
    void late(std::int64_t) const {}
    void lateSpan(const ListTimes&, std::size_t, std::size_t) const {}
};

namespace detail {

inline const Visit& visitOf(const VehicleRoutePlan& plan, int element) {
    return plan.visits[static_cast<std::size_t>(element)];
}

// Walks a run visit by visit from an arrival at its first one. Returns the departure from its last
// visit and adds the late minutes to *late when given (and tells `sums`, for its curves).
template <typename Piece, typename Sums = NoRouteSums>
inline Seconds walkRun(const VehicleRoutePlan& plan, const std::vector<int>& elements,
                       const Piece& piece, Seconds arrival, const Matrix& drive, std::int64_t* late,
                       const Sums& sums = Sums{}) {
    Seconds departure = 0;
    int previousLocation = -1;
    for (int k = 0; k < piece.end - piece.begin; ++k) {
        const int at = piece.reversed ? piece.end - 1 - k : piece.begin + k;
        const Visit& visit =
                plan.visits[static_cast<std::size_t>(elements[static_cast<std::size_t>(at)])];
        if (k > 0) {
            arrival = departure + drive[static_cast<std::size_t>(previousLocation)]
                                       [static_cast<std::size_t>(visit.locationIndex)];
        }
        if (late != nullptr) {
            const std::int64_t minutes = lateMinutesAt(visit, arrival);
            *late += minutes;
            sums.late(minutes);
        }
        departure = std::max(arrival, visit.minStartTime) + visit.serviceDuration;
        previousLocation = visit.locationIndex;
    }
    return departure;
}

// The prefix sums of `curves`. Apart from buildSchedule()'s loop, to keep that one fast without
// curves.
[[gnu::noinline]] inline void buildCurveSums(std::size_t visitCount, ListTimes& times,
                                             const LateCurves& curves) {
    const std::size_t row = visitCount + 1;
    times.cumCurve.assign(row * static_cast<std::size_t>(curves.count), 0);
    for (int c = 0; c < curves.count; ++c) {
        std::int64_t* cum = times.cumCurve.data() + static_cast<std::size_t>(c) * row;
        for (std::size_t k = 0; k < visitCount; ++k) {
            const std::int64_t late = times.cumLate[k + 1] - times.cumLate[k];
            cum[k + 1] = cum[k] + (late > 0 ? curves.of(c, late) : 0);
        }
    }
}

// The present schedule of vehicle `vehicleIndex`, with the prefix sums of `curves` when given.
inline void buildSchedule(const VehicleRoutePlan& plan, int vehicleIndex, ListTimes& times,
                          const LateCurves* curves = nullptr) {
    const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(vehicleIndex)];
    const Matrix& drive = plan.durationsOf(vehicle);
    const std::vector<int>& elements = vehicle.visitIndices;
    times.arrival.resize(elements.size());
    times.leave.resize(elements.size());
    times.cumLate.assign(elements.size() + 1, 0);
    Seconds departure = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;
    for (std::size_t k = 0; k < elements.size(); ++k) {
        const Visit& visit = detail::visitOf(plan, elements[k]);
        const Seconds arrival = departure + drive[static_cast<std::size_t>(previousLocation)]
                                                 [static_cast<std::size_t>(visit.locationIndex)];
        times.arrival[k] = arrival;
        times.cumLate[k + 1] = times.cumLate[k] + lateMinutesAt(visit, arrival);
        departure = std::max(arrival, visit.minStartTime) + visit.serviceDuration;
        times.leave[k] = departure;
        previousLocation = visit.locationIndex;
    }
    if (curves != nullptr) buildCurveSums(elements.size(), times, *curves);
    times.scheduleValid = true;
}

}  // namespace detail

// The schedule vehicle `vehicleIndex` would drive with `pieces` in order, on a plan without breaks
// whose visits have one window each. Exact: the same integers as walkSchedule().
//
// A piece is a run [begin, end) of a list (`list` >= 0, backward when `reversed`) or one detached
// visit (`list` < 0, the visit is `begin`). `lists` gives per list elements(list), times(list) (its
// ListTimes, invalidated when the list changes) and legs(list) (the matrix of its profile).
//
// The unchanged head of the vehicle's own route keeps its times. Any other run is one segment: O(1)
// when nothing on it is late. A run with a late visit is walked until an arrival equals the one in
// its own list; from there its late minutes are a difference of that list's prefix sums. A late run
// of the unassigned list or a reversed late run is walked whole, and so is every run driven on
// another profile.
//
// `sums` lets a caller add up other quantities in the same pass. It is told each piece with the leg
// into it: visit(visit, leg), or run(piece, begin, end, leg, last, ownLegs) with `last` the last
// visit driven and `ownLegs` whether the list's legs are the vehicle's. For lateness curves it is
// told late(minutes) per visit walked and lateSpan(times, from, to) per span that keeps its list's
// times.
template <typename Piece, typename Lists, typename Sums>
[[gnu::always_inline]] inline TimedRoute timeRoute(const VehicleRoutePlan& plan, int vehicleIndex,
                                                   const Piece* pieces, int count,
                                                   bool withLateness, Lists& lists, Sums& sums) {
    const Vehicle& vehicle = plan.vehicles[static_cast<std::size_t>(vehicleIndex)];
    const Matrix& drive = plan.durationsOf(vehicle);
    const int vehicleCount = static_cast<int>(plan.vehicles.size());
    TimedRoute route;
    Seconds departure = vehicle.departureTime;
    int previousLocation = vehicle.startLocationIndex;
    bool any = false;
    for (int i = 0; i < count; ++i) {
        const Piece& piece = pieces[i];
        const int size = piece.end - piece.begin;
        if (size <= 0) continue;
        const bool head = !any;
        any = true;
        if (piece.list < 0 || size == 1) {
            const int element =
                    piece.list < 0
                            ? piece.begin
                            : lists.elements(piece.list)[static_cast<std::size_t>(piece.begin)];
            const Visit& visit = detail::visitOf(plan, element);
            const Seconds arrival = departure +
                                    drive[static_cast<std::size_t>(previousLocation)]
                                         [static_cast<std::size_t>(visit.locationIndex)];
            sums.visit(visit, arrival - departure);
            if (withLateness) {
                const std::int64_t late = lateMinutesAt(visit, arrival);
                route.lateMinutes += late;
                sums.late(late);
            }
            departure = std::max(arrival, visit.minStartTime) + visit.serviceDuration;
            previousLocation = visit.locationIndex;
            continue;
        }
        const std::vector<int>& elements = lists.elements(piece.list);
        const std::size_t b = static_cast<std::size_t>(piece.begin);
        const std::size_t e = static_cast<std::size_t>(piece.end);
        const Visit& first =
                plan.visits[static_cast<std::size_t>(elements[piece.reversed ? e - 1 : b])];
        const Visit& last =
                plan.visits[static_cast<std::size_t>(elements[piece.reversed ? b : e - 1])];
        const Seconds arrival = departure + drive[static_cast<std::size_t>(previousLocation)]
                                                 [static_cast<std::size_t>(first.locationIndex)];
        previousLocation = last.locationIndex;
        const Matrix& legs = lists.legs(piece.list);
        sums.run(piece, b, e, arrival - departure, last, &legs == &drive);
        if (head && piece.list == vehicleIndex && b == 0 && !piece.reversed) {
            ListTimes& own = lists.times(piece.list);
            if (!own.scheduleValid) detail::buildSchedule(plan, piece.list, own, sums.curves());
            if (withLateness) {
                route.lateMinutes += own.cumLate[e];
                sums.lateSpan(own, 0, e);
            }
            departure = own.leave[e - 1];
            continue;
        }
        if (&legs != &drive) {
            std::int64_t* const late = withLateness ? &route.lateMinutes : nullptr;
            // Tell `sums` only when it has curves, so that the walk without them stays fast.
            departure = sums.curves() != nullptr
                                ? detail::walkRun(plan, elements, piece, arrival, drive, late, sums)
                                : detail::walkRun(plan, elements, piece, arrival, drive, late);
            continue;
        }
        ListTimes& times = lists.times(piece.list);
        TimeSegment segment;
        if (piece.reversed) {
            if (!times.backward.valid()) times.backward.build(plan, elements, legs, true);
            segment = times.backward.of(elements.size() - e, elements.size() - b);
        } else {
            if (!times.forward.valid()) times.forward.build(plan, elements, legs, false);
            segment = times.forward.of(b, e);
        }
        if (withLateness && !segment.onTime(arrival)) {
            if (piece.reversed || piece.list >= vehicleCount) {
                if (sums.curves() != nullptr) {
                    detail::walkRun(plan, elements, piece, arrival, drive, &route.lateMinutes,
                                    sums);
                } else {
                    detail::walkRun(plan, elements, piece, arrival, drive, &route.lateMinutes);
                }
            } else {
                if (!times.scheduleValid) {
                    detail::buildSchedule(plan, piece.list, times, sums.curves());
                }
                // Walk until the arrival equals the list's own.
                Seconds at = arrival;
                Seconds leave = 0;
                int from = -1;
                for (std::size_t k = b; k < e; ++k) {
                    const Visit& visit = detail::visitOf(plan, elements[k]);
                    if (from >= 0) {
                        at = leave + drive[static_cast<std::size_t>(from)]
                                          [static_cast<std::size_t>(visit.locationIndex)];
                    }
                    if (at == times.arrival[k]) {
                        route.lateMinutes += times.cumLate[e] - times.cumLate[k];
                        sums.lateSpan(times, k, e);
                        break;
                    }
                    const std::int64_t late = lateMinutesAt(visit, at);
                    route.lateMinutes += late;
                    sums.late(late);
                    leave = std::max(at, visit.minStartTime) + visit.serviceDuration;
                    from = visit.locationIndex;
                }
            }
        }
        departure = segment.departure(arrival);
    }
    route.end = any ? departure + vehicle.endLeg(drive, previousLocation) : vehicle.departureTime;
    return route;
}

template <typename Piece, typename Lists>
inline TimedRoute timeRoute(const VehicleRoutePlan& plan, int vehicleIndex, const Piece* pieces,
                            int count, bool withLateness, Lists& lists) {
    const NoRouteSums none;
    return timeRoute(plan, vehicleIndex, pieces, count, withLateness, lists, none);
}

}  // namespace vrp

#endif  // VRP_MODEL_TIME_SEGMENTS_HPP
