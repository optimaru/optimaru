#ifndef PDP_SCORE_CONSTRAINT_ROUTE_WALKS_HPP
#define PDP_SCORE_CONSTRAINT_ROUTE_WALKS_HPP

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "optimaru/score/constraint/context_global.hpp"
#include "optimaru/score/constraint/preview_slots.hpp"
#include "pdp/model/domain.hpp"
#include "pdp/score/calculation/score_calculator.hpp"

namespace pdp {

namespace detail {

// Where the two stops of a request are: the vehicle, or -1 for no route (the
// unassigned pool, or no list at all), and the position on its route.
struct RequestPlaces {
    int pickupUnit = -1;
    int pickupPosition = -1;
    int dropoffUnit = -1;
    int dropoffPosition = -1;
};

// ---------------------------------------------------------------------------
// RouteWalks -- one view of the plan for every component
// ---------------------------------------------------------------------------
// The components read two things: what a vehicle's schedule and load come to
// along its route, and where the two stops of a request are. They share this
// context, which keeps
//   - per route, the walk after every stop, so a changed or a previewed route
//     is walked from its first change on;
//   - per stop, its vehicle and position, and the requests whose stops the
//     last change moved, before and after, so a component about requests
//     re-prices those and no others.
// A changed list is marked (on_list_changed). Its walk is taken up when a
// component next reads that route, which can be between the two edits of one
// move; the places are taken up for all marked lists together, when a
// component next asks about requests, which is at a score or a preview: a
// stop carried from one route to another is seen in its new place only.
struct RouteWalks final : optimaru::ResetOnceContext {
    static constexpr const char* kKey = "pdp.route-walks.v1";

    // A route after its last stop, the leg to the end depot included.
    struct Totals {
        Seconds driving = 0;
        Seconds endTime = 0;       // the departure time for an empty route
        Seconds latency = 0;       // the arrivals after the departure, summed
        std::int64_t late = 0;     // minutes past the stops' windows, each rounded up
        std::int64_t excess = 0;   // load over the capacity, summed over the stops
        std::int64_t carried = 0;  // the demand of every request picked up
        int stops = 0;
    };
    // A request the change moves, or changes the position of, a stop of.
    struct MovedRequest {
        int delivery;
        RequestPlaces before;
        RequestPlaces after;
    };

    void prepare(const PdpRoutePlan& plan) {
        if (!claimReset()) return;
        plan_ = &plan;
        stops_.clear();
        for (const Node& node : plan.nodes) {
            const int demand = plan.deliveries[static_cast<std::size_t>(node.deliveryIndex)].demand;
            stops_.push_back({node.minStartTime, node.serviceDuration, node.maxEndTime,
                              node.locationIndex, node.deliveryIndex,
                              node.pickup ? demand : -demand, node.pickup});
        }
        places_.assign(plan.nodes.size(), {});
        previewed_.assign(plan.nodes.size(), {});
        previewedAt_.assign(plan.nodes.size(), 0);
        touchedAt_.assign(plan.deliveries.size(), 0);
        tick_ = 0;
        routes_.resize(plan.vehicles.size());
        marked_.clear();
        for (std::size_t r = 0; r < routes_.size(); ++r) {
            routes_[r].nodes.clear();
            routes_[r].after.assign(1, startOf(plan.vehicles[r]));
            routes_[r].placed.clear();
            routes_[r].marked = false;
            mark(static_cast<int>(r));
        }
        slots_.clear();
        movedPass_ = 0;
    }

    void on_list_changed(int list) override {
        // A stop in the pool is on no route, like one in no list.
        if (list < static_cast<int>(routes_.size())) mark(list);
    }

    // `route` holding `members`: the kept figures when that is what it holds
    // now, a walk otherwise.
    Totals holding(int route, const std::vector<int>& members) const {
        const Route& now = walked(route);
        if (now.nodes == members) return now.totals;
        const Vehicle& vehicle = plan_->vehicles[route];
        const Matrix& durations = plan_->durationsOf(vehicle);
        State state = startOf(vehicle);
        for (const int node : members) step(vehicle, durations, state, node);
        return totalsOf(vehicle, durations, state);
    }

    // `route` holding the pieces of a previewed move.
    const Totals& candidate(int route, const optimaru::ListPiece* pieces, int count) const {
        const auto claim = slots_.claim(preview_pass, route);
        if (!claim.fresh) return claim.value;
        const Vehicle& vehicle = plan_->vehicles[route];
        const Matrix& durations = plan_->durationsOf(vehicle);
        const int head = headOf(route, pieces, count);
        State state = walked(route).after[static_cast<std::size_t>(head)];
        for_each_stop(pieces + (head > 0), pieces + count,
                      [&](int node) { step(vehicle, durations, state, node); });
        claim.value = totalsOf(vehicle, durations, state);
        return claim.value;
    }

    // Counts the changes taken up. A component that saw the version before
    // this one brings its total up to date with lastMoved() alone.
    std::uint64_t version() const {
        place();
        return version_;
    }
    const std::vector<MovedRequest>& lastMoved() const { return lastMoved_; }
    RequestPlaces placesOf(int delivery) const {
        return placesFrom(delivery, [&](int node) { return places_[node]; });
    }

    // What a previewed move would move.
    const std::vector<MovedRequest>& moved(const optimaru::PreviewedUnit* changes,
                                           int count) const {
        if (preview_pass != 0 && movedPass_ == preview_pass) return moved_;
        place();
        movedPass_ = preview_pass;
        moved_.clear();
        const std::uint64_t tick = ++tick_;
        const int routes = static_cast<int>(routes_.size());
        for (int c = 0; c < count; ++c) {
            const optimaru::PreviewedUnit& change = changes[c];
            const bool route = change.unit < routes;
            const int head = route ? headOf(change.unit, change.pieces, change.piece_count) : 0;
            int position = head;
            for_each_stop(change.pieces + (head > 0), change.pieces + change.piece_count,
                          [&](int node) {
                              previewed_[node] = route ? Place{change.unit, position++} : Place{};
                              previewedAt_[node] = tick;
                          });
        }
        // Behind the head of a changed route, a stop that no candidate list
        // holds is in no list.
        const auto placeAfter = [&](int node) {
            if (previewedAt_[node] == tick) return previewed_[node];
            const Place& place = places_[node];
            for (int c = 0; c < count; ++c) {
                if (changes[c].unit == place.unit &&
                    place.position >= headOf(place.unit, changes[c].pieces, changes[c].piece_count))
                    return Place{};
            }
            return place;
        };
        const auto touch = [&](int node) {
            const int delivery = stops_[node].delivery;
            if (touchedAt_[delivery] == tick) return;
            touchedAt_[delivery] = tick;
            moved_.push_back({delivery, placesOf(delivery), placesFrom(delivery, placeAfter)});
        };
        for (int c = 0; c < count; ++c) {
            const optimaru::PreviewedUnit& change = changes[c];
            if (change.unit >= routes) continue;  // a stop that joins the pool left a route
            const int head = headOf(change.unit, change.pieces, change.piece_count);
            const std::vector<int>& nodes = routes_[change.unit].placed;
            for (std::size_t i = static_cast<std::size_t>(head); i < nodes.size(); ++i)
                touch(nodes[i]);
            for_each_stop(change.pieces + (head > 0), change.pieces + change.piece_count, touch);
        }
        return moved_;
    }

private:
    // What the walk reads of a stop.
    struct Stop {
        Seconds minStart;
        Seconds service;
        Seconds maxEnd;
        int location;
        int delivery;
        int load;  // the change of the vehicle's load
        bool pickup;
    };
    struct State {
        Seconds departure = 0;
        Seconds driving = 0;
        Seconds latency = 0;
        std::int64_t late = 0;
        std::int64_t excess = 0;
        std::int64_t load = 0;
        std::int64_t carried = 0;
        int location = -1;
        int stops = 0;
    };
    struct Place {
        int unit = -1;
        int position = -1;
    };
    struct Route {
        bool stale = false;        // the walk is out of date
        std::vector<int> nodes;    // as walked last
        std::vector<State> after;  // [k]: after the first k stops
        Totals totals;
        bool marked = false;      // the places are out of date
        std::vector<int> placed;  // the stops as placed last
    };

    static State startOf(const Vehicle& vehicle) {
        State state;
        state.departure = vehicle.departureTime;
        state.location = vehicle.startLocationIndex;
        return state;
    }
    void step(const Vehicle& vehicle, const Matrix& durations, State& state, int node) const {
        const Stop& stop = stops_[node];
        const Seconds leg = durations[static_cast<std::size_t>(state.location)]
                                     [static_cast<std::size_t>(stop.location)];
        const Seconds arrival = state.departure + leg;
        state.driving += leg;
        state.latency += std::max<Seconds>(0, arrival - vehicle.departureTime);
        if (arrival + stop.service > stop.maxEnd)
            state.late += ScoreCalculator::ceilToMinutes(arrival + stop.service - stop.maxEnd);
        state.departure = std::max(arrival, stop.minStart) + stop.service;
        state.load += stop.load;
        state.excess += std::max<std::int64_t>(0, state.load - vehicle.capacity);
        if (stop.pickup) state.carried += stop.load;
        state.location = stop.location;
        ++state.stops;
    }
    static Totals totalsOf(const Vehicle& vehicle, const Matrix& durations, const State& state) {
        // An open route ends when its last stop is left; an idle vehicle
        // drives nothing.
        const Seconds home = state.stops > 0 ? vehicle.endLeg(durations, state.location) : 0;
        return {state.driving + home, state.departure + home, state.latency, state.late,
                state.excess,         state.carried,          state.stops};
    }

    // How many stops of `route` its candidate keeps in place at the front.
    static int headOf(int route, const optimaru::ListPiece* pieces, int count) {
        return count > 0 && pieces[0].list == route && pieces[0].begin == 0 && !pieces[0].reversed
                       ? pieces[0].end
                       : 0;
    }
    template <typename OnStop>
    void for_each_stop(const optimaru::ListPiece* piece, const optimaru::ListPiece* end,
                       OnStop&& onStop) const {
        for (; piece < end; ++piece) {
            if (piece->detached()) {
                onStop(piece->begin);
                continue;
            }
            const std::vector<int>& nodes =
                    optimaru::SolutionTraits<PdpRoutePlan>::list_of(*plan_, piece->list);
            if (piece->reversed) {
                for (int i = piece->end - 1; i >= piece->begin; --i) onStop(nodes[i]);
            } else {
                for (int i = piece->begin; i < piece->end; ++i) onStop(nodes[i]);
            }
        }
    }
    template <typename PlaceOf>
    RequestPlaces placesFrom(int delivery, PlaceOf&& placeOf) const {
        const Delivery& request = plan_->deliveries[static_cast<std::size_t>(delivery)];
        const Place pickup = placeOf(request.pickupNodeIndex);
        const Place dropoff = placeOf(request.dropoffNodeIndex);
        return {pickup.unit, pickup.position, dropoff.unit, dropoff.position};
    }

    void mark(int route) {
        routes_[route].stale = true;
        if (routes_[route].marked) return;
        routes_[route].marked = true;
        marked_.push_back(route);
    }
    static std::size_t sameHead(const std::vector<int>& a, const std::vector<int>& b) {
        const std::size_t shorter = std::min(a.size(), b.size());
        std::size_t head = 0;
        while (head < shorter && a[head] == b[head]) ++head;
        return head;
    }

    // `route` walked as it is now, from its first change on.
    const Route& walked(int r) const {
        Route& route = routes_[r];
        if (!route.stale) return route;
        const Vehicle& vehicle = plan_->vehicles[r];
        const Matrix& durations = plan_->durationsOf(vehicle);
        const std::vector<int>& nodes = vehicle.nodeIndices;
        const std::size_t head = sameHead(route.nodes, nodes);
        route.nodes.resize(head);
        route.nodes.insert(route.nodes.end(), nodes.begin() + static_cast<std::ptrdiff_t>(head),
                           nodes.end());
        route.after.resize(nodes.size() + 1);
        for (std::size_t i = head; i < nodes.size(); ++i) {
            route.after[i + 1] = route.after[i];
            step(vehicle, durations, route.after[i + 1], nodes[i]);
        }
        route.totals = totalsOf(vehicle, durations, route.after.back());
        route.stale = false;
        return route;
    }

    // Places the stops of every marked list: first each leaves its old place,
    // then the stops of the lists as they are now take theirs.
    void place() const {
        if (marked_.empty()) return;
        ++version_;
        lastMoved_.clear();
        const std::uint64_t tick = ++tick_;
        const auto touch = [&](int node) {
            const int delivery = stops_[node].delivery;
            if (touchedAt_[delivery] == tick) return;
            touchedAt_[delivery] = tick;
            lastMoved_.push_back({delivery, placesOf(delivery), {}});
        };
        for (const int r : marked_) {
            std::vector<int>& placed = routes_[r].placed;
            const std::size_t head = sameHead(placed, plan_->vehicles[r].nodeIndices);
            for (std::size_t i = head; i < placed.size(); ++i) {
                touch(placed[i]);
                places_[placed[i]] = Place{};
            }
            placed.resize(head);
        }
        for (const int r : marked_) {
            std::vector<int>& placed = routes_[r].placed;
            const std::vector<int>& nodes = plan_->vehicles[r].nodeIndices;
            for (std::size_t i = placed.size(); i < nodes.size(); ++i) {
                touch(nodes[i]);
                assert(places_[nodes[i]].unit < 0);  // on one route: no move is half made
                places_[nodes[i]] = {r, static_cast<int>(i)};
                placed.push_back(nodes[i]);
            }
            routes_[r].marked = false;
        }
        for (MovedRequest& request : lastMoved_) request.after = placesOf(request.delivery);
        marked_.clear();
    }

    const PdpRoutePlan* plan_ = nullptr;
    std::vector<Stop> stops_;  // per node
    mutable std::vector<Route> routes_;
    mutable std::vector<int> marked_;
    mutable std::vector<Place> places_;  // per node
    mutable std::uint64_t version_ = 0;
    mutable std::vector<MovedRequest> lastMoved_;
    mutable optimaru::PreviewSlots<Totals> slots_;
    // A preview's answer, kept for the pass, and its scratch.
    mutable std::vector<MovedRequest> moved_;
    mutable std::uint64_t movedPass_ = 0;
    mutable std::vector<Place> previewed_;            // per node
    mutable std::vector<std::uint64_t> previewedAt_;  // per node, the tick it was set
    mutable std::vector<std::uint64_t> touchedAt_;    // per delivery
    mutable std::uint64_t tick_ = 0;
};

}  // namespace detail

}  // namespace pdp

#endif  // PDP_SCORE_CONSTRAINT_ROUTE_WALKS_HPP
