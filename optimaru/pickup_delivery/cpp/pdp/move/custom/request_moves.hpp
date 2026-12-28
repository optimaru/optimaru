#ifndef PDP_MOVE_CUSTOM_REQUEST_MOVES_HPP
#define PDP_MOVE_CUSTOM_REQUEST_MOVES_HPP

#include <memory>
#include <vector>

#include "pdp/model/domain.hpp"
#include "pdp/move/custom/request_insertion.hpp"
#include "optimaru/move/custom/operators.hpp"

namespace pdp {

// Moves of whole requests: a pickup and its dropoff leave a route together and come back together,
// each request at its cheapest feasible slot pair (request_insertion.hpp). No candidate has a split
// or half routed request.
//
//   requestRuinRecreate  takes 1 to ruinMaxRequests requests out and puts them
//                        back (Shaw 1998; Ropke & Pisinger, "An Adaptive Large
//                        Neighborhood Search Heuristic for the Pickup and
//                        Delivery Problem with Time Windows", 2006): random
//                        ones, related ones, the most expensive ones, those of
//                        one route, or those of stretches of nearby routes. The
//                        reinsertion is cheapest first in random order or
//                        regret-k, with blinks, and also tries unassigned
//                        requests.
//   bundleRelocate       moves up to bundleMaxRequests requests whose pickups
//                        follow each other on one route to one other route.
//   bundleExchange       swaps such a bundle with one of a nearby route; the
//                        two sizes are independent.
//
// The requests of a group are one unit in all three: taken out together, and put back on one
// vehicle or left out together. The moves read the plan only, never the constraints, so they work
// with any calculator.
struct RequestMoveSettings {
    bool ruinRecreate = true;
    // The most requests one requestRuinRecreate takes out: at least 1, and never more than two
    // fifths of the plan's. A request brings its whole group, which can take the count past this.
    int ruinMaxRequests = 20;
    // Regret-k on half of the reinsertions, the others cheapest first in random order; below 2,
    // always the latter.
    int regretK = 3;
    // The chance that a reinsertion skips a candidate slot; 0 = off.
    double blinkRate = 0.01;

    bool bundleMoves = true;
    // The most requests in one bundle (at least 1); a group counts as one.
    int bundleMaxRequests = 3;
};

// The moves the settings turn on, for optimaru::Solver::add_move_operator. They share their working
// state, so they belong to one engine and one solve; `groups` is built from that solve's plan.
std::vector<std::unique_ptr<optimaru::MoveOperator<PdpRoutePlan>>> makeRequestMoves(
        const RequestMoveSettings& settings, std::shared_ptr<const RequestGroups> groups);

}  // namespace pdp

#endif  // PDP_MOVE_CUSTOM_REQUEST_MOVES_HPP
