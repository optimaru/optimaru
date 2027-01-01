// pybind11 bindings of the pickup-and-delivery C++ core.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>

#include "pdp/constraints.hpp"
#include "pdp/model/demo_data.hpp"
#include "pdp/model/domain.hpp"
#include "pdp/model/haversine.hpp"
#include "pdp/score/calculation/score_calculator.hpp"
#include "pdp/solver.hpp"
#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// A build's own constraints (optimaru::python::ConstraintExtension). This repository has none.
#if __has_include("pdp/ext/constraints.hpp")
#include "pdp/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace pdp;
namespace opy = optimaru::python;

PYBIND11_MODULE(_core, m) {
    m.doc() = "Pickup and delivery: the compiled engine module.";

    opy::bind_score<Score>(m);

    py::class_<Location>(m, "Location", py::module_local())
            .def(py::init([](double latitude, double longitude) {
                     Location l;
                     l.latitude = latitude;
                     l.longitude = longitude;
                     return l;
                 }),
                 py::arg("latitude"), py::arg("longitude"))
            .def_readwrite("latitude", &Location::latitude)
            .def_readwrite("longitude", &Location::longitude)
            .def_readonly("index", &Location::index);

    py::class_<Node>(m, "Node", py::module_local())
            .def(py::init([](std::string id, int locationIndex, Seconds minStart, Seconds maxEnd,
                             Seconds service, int deliveryIndex, bool pickup) {
                     Node n;
                     n.id = std::move(id);
                     n.locationIndex = locationIndex;
                     n.minStartTime = minStart;
                     n.maxEndTime = maxEnd;
                     n.serviceDuration = service;
                     n.deliveryIndex = deliveryIndex;
                     n.pickup = pickup;
                     return n;
                 }),
                 py::arg("id"), py::arg("location_index"), py::arg("min_start_time"),
                 py::arg("max_end_time"), py::arg("service_duration"), py::arg("delivery_index"),
                 py::arg("pickup"))
            .def_readwrite("id", &Node::id)
            .def_readwrite("location_index", &Node::locationIndex)
            .def_readwrite("min_start_time", &Node::minStartTime)
            .def_readwrite("max_end_time", &Node::maxEndTime)
            .def_readwrite("service_duration", &Node::serviceDuration)
            .def_readwrite("delivery_index", &Node::deliveryIndex)
            .def_readwrite("pickup", &Node::pickup)
            .def_readonly("vehicle_index", &Node::vehicleIndex)
            .def_readonly("arrival_time", &Node::arrivalTime);

    py::class_<Delivery>(m, "Delivery", py::module_local())
            .def(py::init([](std::string id, int pickupNode, int dropoffNode, int demand,
                             Seconds orderTime, int requiredVehicleIndex, int groupIndex) {
                     Delivery d;
                     d.id = std::move(id);
                     d.pickupNodeIndex = pickupNode;
                     d.dropoffNodeIndex = dropoffNode;
                     d.demand = demand;
                     d.orderTime = orderTime;
                     d.requiredVehicleIndex = requiredVehicleIndex;
                     d.groupIndex = groupIndex;
                     return d;
                 }),
                 py::arg("id"), py::arg("pickup_node_index"), py::arg("dropoff_node_index"),
                 py::arg("demand"), py::arg("order_time") = 0,
                 py::arg("required_vehicle_index") = -1, py::arg("group_index") = -1)
            .def_readwrite("id", &Delivery::id)
            .def_readwrite("pickup_node_index", &Delivery::pickupNodeIndex)
            .def_readwrite("dropoff_node_index", &Delivery::dropoffNodeIndex)
            .def_readwrite("demand", &Delivery::demand)
            .def_readwrite("order_time", &Delivery::orderTime)
            .def_readwrite("required_vehicle_index", &Delivery::requiredVehicleIndex)
            .def_readwrite("group_index", &Delivery::groupIndex);

    py::class_<ProfileRequests>(m, "ProfileRequests", py::module_local())
            .def(py::init([](std::vector<int> forbidden, std::vector<int> preferred) {
                     ProfileRequests entry;
                     entry.forbiddenRequestIndices = std::move(forbidden);
                     entry.preferredRequestIndices = std::move(preferred);
                     return entry;
                 }),
                 py::arg("forbidden_request_indices") = std::vector<int>{},
                 py::arg("preferred_request_indices") = std::vector<int>{})
            .def_readwrite("forbidden_request_indices", &ProfileRequests::forbiddenRequestIndices)
            .def_readwrite("preferred_request_indices", &ProfileRequests::preferredRequestIndices);

    py::class_<Vehicle>(m, "Vehicle", py::module_local())
            .def(py::init([](std::string id, int capacity, int startLocationIndex,
                             Seconds departureTime, Seconds maxTravelTime, Seconds maxRouteDuration,
                             Seconds maxEndTime, int maxStops, double minLoadRatio,
                             double fixedCost, double maxRouteRadiusMeters, int endLocationIndex,
                             int profileIndex, int profileRequestsIndex) {
                     Vehicle v;
                     v.id = std::move(id);
                     v.capacity = capacity;
                     v.startLocationIndex = startLocationIndex;
                     v.endLocationIndex = endLocationIndex;
                     v.profileIndex = profileIndex;
                     v.profileRequestsIndex = profileRequestsIndex;
                     v.departureTime = departureTime;
                     v.maxTravelTime = maxTravelTime;
                     v.maxRouteDuration = maxRouteDuration;
                     v.maxEndTime = maxEndTime;
                     v.maxStops = maxStops;
                     v.minLoadRatio = minLoadRatio;
                     v.fixedCost = fixedCost;
                     v.maxRouteRadiusMeters = maxRouteRadiusMeters;
                     return v;
                 }),
                 py::arg("id"), py::arg("capacity"), py::arg("start_location_index"),
                 py::arg("departure_time") = 0, py::arg("max_travel_time") = 0,
                 py::arg("max_route_duration") = 0, py::arg("max_end_time") = 0,
                 py::arg("max_stops") = 0, py::arg("min_load_ratio") = 0.0,
                 py::arg("fixed_cost") = 0.0, py::arg("max_route_radius_meters") = 0.0,
                 py::arg("end_location_index") = -1, py::arg("profile_index") = 0,
                 py::arg("profile_requests_index") = -1)
            .def_readwrite("id", &Vehicle::id)
            .def_readwrite("capacity", &Vehicle::capacity)
            .def_readwrite("start_location_index", &Vehicle::startLocationIndex)
            .def_readwrite("end_location_index", &Vehicle::endLocationIndex,
                           "Where the route ends; -1 for an open route (the default), which "
                           "ends at its last stop.")
            .def_readwrite("profile_index", &Vehicle::profileIndex,
                           "Which of the plan's matrices the vehicle drives on.")
            .def_readwrite("profile_requests_index", &Vehicle::profileRequestsIndex,
                           "Which entry of the plan's profile_requests says what the vehicle may "
                           "carry; -1 for none.")
            .def_readwrite("departure_time", &Vehicle::departureTime)
            .def_readwrite("max_travel_time", &Vehicle::maxTravelTime)
            .def_readwrite("max_route_duration", &Vehicle::maxRouteDuration)
            .def_readwrite("max_end_time", &Vehicle::maxEndTime)
            .def_readwrite("max_stops", &Vehicle::maxStops)
            .def_readwrite("min_load_ratio", &Vehicle::minLoadRatio)
            .def_readwrite("fixed_cost", &Vehicle::fixedCost)
            .def_readwrite("max_route_radius_meters", &Vehicle::maxRouteRadiusMeters)
            .def_readwrite("node_indices", &Vehicle::nodeIndices)
            .def_readwrite("pinned_node_indices", &Vehicle::pinnedNodeIndices);

    using OptionalMatrices = std::optional<std::vector<std::optional<Matrix>>>;
    py::class_<PdpRoutePlan>(m, "PdpRoutePlan", py::module_local())
            .def(py::init([](std::string name, std::vector<Location> locations,
                             std::vector<Vehicle> vehicles, std::vector<Node> nodes,
                             std::vector<Delivery> deliveries, OptionalMatrices durations,
                             OptionalMatrices distances,
                             std::vector<ProfileRequests> profileRequests) {
                     PdpRoutePlan plan;
                     plan.name = std::move(name);
                     plan.locations = std::move(locations);
                     for (std::size_t i = 0; i < plan.locations.size(); ++i)
                         plan.locations[i].index = static_cast<int>(i);
                     plan.vehicles = std::move(vehicles);
                     plan.nodes = std::move(nodes);
                     plan.deliveries = std::move(deliveries);
                     plan.profileRequests = std::move(profileRequests);
                     // One matrix per profile; one left out or None is filled from the coordinates
                     // (haversine).
                     const std::size_t n = plan.locations.size();
                     auto take = [n](OptionalMatrices& given,
                                     std::vector<optimaru::Shared<Matrix>>& into,
                                     const char* what) {
                         if (!given) return;
                         for (std::optional<Matrix>& matrix : *given) {
                             if (matrix) {
                                 bool square = matrix->size() == n;
                                 for (const auto& row : *matrix) square = square && row.size() == n;
                                 if (!square)
                                     throw std::invalid_argument(
                                             std::string(what) +
                                             " must be square matrices over the locations");
                                 into.emplace_back(std::move(*matrix));
                             } else {
                                 into.emplace_back();
                             }
                         }
                     };
                     take(durations, plan.durationMatrices, "durations");
                     take(distances, plan.distanceMatrices, "distances");
                     HaversineDrivingTimeCalculator::fillMissingMatrices(plan);
                     const int profiles = static_cast<int>(plan.durationMatrices.size());
                     const int locationCount = static_cast<int>(n);
                     for (const Vehicle& v : plan.vehicles) {
                         if (v.profileIndex < 0 || v.profileIndex >= profiles)
                             throw std::invalid_argument("vehicle " + v.id + ": profile_index " +
                                                         std::to_string(v.profileIndex) +
                                                         " is not one of the " +
                                                         std::to_string(profiles) + " profiles");
                         if (v.startLocationIndex < 0 || v.startLocationIndex >= locationCount ||
                             v.endLocationIndex < -1 || v.endLocationIndex >= locationCount)
                             throw std::invalid_argument(
                                     "vehicle " + v.id +
                                     ": a depot location index is out of range");
                     }
                     checkProfileRequests(plan);
                     return plan;
                 }),
                 py::arg("name"), py::arg("locations"), py::arg("vehicles"), py::arg("nodes"),
                 py::arg("deliveries"), py::arg("durations") = py::none(),
                 py::arg("distances") = py::none(),
                 py::arg("profile_requests") = std::vector<ProfileRequests>{},
                 "Profiles: as many as the longer of durations / distances lists (one at "
                 "least); a matrix not given is filled from the coordinates. profile_requests: "
                 "what each kind of vehicle may not carry or is preferred for, named by "
                 "Vehicle.profile_requests_index.")
            .def_readonly("name", &PdpRoutePlan::name)
            .def_readonly("locations", &PdpRoutePlan::locations)
            .def_readwrite("vehicles", &PdpRoutePlan::vehicles)
            .def_readonly("nodes", &PdpRoutePlan::nodes)
            .def_readonly("deliveries", &PdpRoutePlan::deliveries)
            .def_readonly("profile_requests", &PdpRoutePlan::profileRequests)
            .def_readwrite("unassigned_node_indices", &PdpRoutePlan::unassignedNodeIndices)
            .def("rebuild_unassigned_pool", &PdpRoutePlan::rebuildUnassignedPool,
                 "Recompute unassigned_node_indices from the current routes.")
            .def_readonly("score", &PdpRoutePlan::score)
            .def_property_readonly(
                    "profile_count",
                    [](const PdpRoutePlan& plan) { return plan.durationMatrices.size(); })
            .def(
                    "driving_time",
                    [](const PdpRoutePlan& plan, int from, int to, int profile) {
                        return plan.durationMatrices.at(static_cast<std::size_t>(profile))
                                .get()
                                .at(static_cast<std::size_t>(from))
                                .at(static_cast<std::size_t>(to));
                    },
                    py::arg("from_location"), py::arg("to_location"), py::arg("profile") = 0,
                    "Driving seconds between two location indices in a profile.")
            .def(
                    "driving_distance",
                    [](const PdpRoutePlan& plan, int from, int to, int profile) {
                        return plan.distanceMatrices.at(static_cast<std::size_t>(profile))
                                .get()
                                .at(static_cast<std::size_t>(from))
                                .at(static_cast<std::size_t>(to));
                    },
                    py::arg("from_location"), py::arg("to_location"), py::arg("profile") = 0,
                    "Driving meters between two location indices in a profile.")
            .def("routes",
                 [](const PdpRoutePlan& plan) {
                     py::dict out;
                     for (const Vehicle& v : plan.vehicles) {
                         py::list route;
                         for (int i : v.nodeIndices)
                             route.append(plan.nodes[static_cast<std::size_t>(i)].id);
                         out[py::str(v.id)] = route;
                     }
                     return out;
                 })
            .def("unassigned_delivery_ids", [](const PdpRoutePlan& plan) {
                py::list out;
                for (const Delivery& d : plan.deliveries) {
                    const Node& pickup = plan.nodes[static_cast<std::size_t>(d.pickupNodeIndex)];
                    if (pickup.vehicleIndex < 0) out.append(d.id);
                }
                return out;
            });

    m.def(
            "calculate_score", [](PdpRoutePlan& plan) { return calculateScore(plan); },
            py::arg("plan"),
            "Recompute the derived fields (vehicle_index, arrival_time) and the "
            "hard / medium / soft score (also stores plan.score). The score is the "
            "one solve(plan) stores: the default constraints at their default weights.");

    m.def("build_random_instance", &buildRandomInstance, py::arg("request_count"),
          py::arg("vehicle_count"), py::arg("seed") = 0,
          "A randomly generated PDPTW instance, for demos and benchmarks.");

    opy::bind_acceptor_type(m);

    py::enum_<optimaru::SelectionScheme>(m, "OperatorSelectionType", py::module_local())
            .value("ROULETTE_WHEEL", optimaru::SelectionScheme::RouletteWheel)
            .value("SEGMENTED_ROULETTE_WHEEL", optimaru::SelectionScheme::SegmentedRouletteWheel)
            .value("ALPHA_UCB", optimaru::SelectionScheme::AlphaUcb)
            .value("RANDOM", optimaru::SelectionScheme::Uniform);

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("construction.first_fit_decreasing",
                           &Solver::Config::first_fit_decreasing)
            .def_readwrite("construction.pair_heuristic",
                           &Solver::Config::pair_construction_heuristic)
            .def_property(
                    "stop.target_score",
                    [](const Solver::Config& c) {
                        return py::make_tuple(c.target_score.hard, c.target_score.medium,
                                              c.target_score.soft);
                    },
                    [](Solver::Config& c,
                       std::tuple<std::int64_t, std::int64_t, std::int64_t> hms) {
                        c.target_score =
                                Score{std::get<0>(hms), std::get<1>(hms), std::get<2>(hms)};
                    })
            .def_readwrite("strategies.route_elimination_weight",
                           &Solver::Config::route_elimination_weight)
            .def_readwrite("strategies.route_elimination_max_size",
                           &Solver::Config::route_elimination_max_size)
            .def_readwrite("strategies.descent_weight", &Solver::Config::descent_weight)
            .def_readwrite("strategies.descent_max_sweeps", &Solver::Config::descent_max_sweeps)
            .def_readwrite("custom_moves.bundle", &Solver::Config::bundle_moves)
            .def_property(
                    "custom_moves.bundle_max_requests",
                    [](const Solver::Config& c) { return c.bundle_max_requests; },
                    [](Solver::Config& c, int count) {
                        if (count <= 0) {
                            throw py::value_error(
                                    "custom_moves.bundle_max_requests must be positive");
                        }
                        c.bundle_max_requests = count;
                    })
            .def_readwrite("custom_moves.pair", &Solver::Config::pair_moves)
            .def_readwrite("custom_moves.pair_assignment_probability",
                           &Solver::Config::pair_assignment_probability)
            .def_readwrite("custom_moves.pair_repair_probability",
                           &Solver::Config::pair_repair_probability)
            .def_readwrite("custom_moves.pair_exchange", &Solver::Config::pair_exchange_moves)
            .def_readwrite("custom_moves.pair_exchange_min_nodes",
                           &Solver::Config::pair_exchange_min_nodes)
            .def_readwrite("moves.relocate_weight", &Solver::Config::relocate_weight)
            .def_readwrite("moves.list_swap_weight", &Solver::Config::list_swap_weight)
            .def_readwrite("moves.two_opt_weight", &Solver::Config::two_opt_weight)
            .def_readwrite("moves.or_opt_weight", &Solver::Config::or_opt_weight)
            .def_readwrite("moves.tail_swap_weight", &Solver::Config::tail_swap_weight)
            .def_readwrite("moves.inter_exchange_weight", &Solver::Config::cross_exchange_weight)
            .def_readwrite("moves.inter_exchange_max_segment",
                           &Solver::Config::cross_exchange_max_run)
            .def_readwrite("selection.driving_time_nearby", &Solver::Config::driving_time_nearby)
            .def_readwrite("selection.driving_time_nearby_size",
                           &Solver::Config::driving_time_nearby_size)
            .def_readwrite("selection.driving_time_nearby_probability",
                           &Solver::Config::driving_time_nearby_probability)
            .def_readwrite("ruin_recreate.selection_type",
                           &Solver::Config::ruin_recreate_selection_type)
            .def_readwrite("ruin_recreate.selection_segment_length",
                           &Solver::Config::ruin_recreate_selection_segment_length)
            .def_readwrite("ruin_recreate.selection_alpha",
                           &Solver::Config::ruin_recreate_selection_alpha)
            .def_readwrite("ruin_recreate.sisr_ruin", &Solver::Config::sisr_ruin)
            .def_readwrite("ruin_recreate.sisr_max_string_removals",
                           &Solver::Config::sisr_max_string_removals)
            .def_readwrite("ruin_recreate.sisr_max_string_size",
                           &Solver::Config::sisr_max_string_size)
            .def_readwrite("ruin_recreate.route_ruin", &Solver::Config::route_ruin)
            .def_readwrite("ruin_recreate.request_ruin", &Solver::Config::request_ruin_recreate)
            .def_property(
                    "ruin_recreate.request_ruin_max_requests",
                    [](const Solver::Config& c) { return c.request_ruin_max_requests; },
                    [](Solver::Config& c, int count) {
                        if (count <= 0) {
                            throw py::value_error(
                                    "ruin_recreate.request_ruin_max_requests must be positive");
                        }
                        c.request_ruin_max_requests = count;
                    })
            .def_readwrite("ruin_recreate.pair_ruin", &Solver::Config::pair_ruin)
            .def_readwrite("ruin_recreate.regret_k", &Solver::Config::regret_k)
            .def_readwrite("ruin_recreate.blink_rate", &Solver::Config::blink_rate);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            .def(
                    "solve", [](Solver& solver, PdpRoutePlan& plan) { solver.solve(plan); },
                    py::arg("plan"),
                    // Without the GIL, so that the workers of a multi-start can call on_new_best.
                    py::call_guard<py::gil_scoped_release>())
            // The picks are Python objects, so they are read with the GIL held: the first
            // calculator before the solve releases it (a bad pick raises before anything starts),
            // the others by the factory, which takes the GIL back. A calculator keeps no Python
            // reference.
            //
            // At the end only the derived fields are refreshed: plan.score already holds this
            // calculator's score.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, PdpRoutePlan& plan, const py::object& constraints) {
                        checkProfileRequests(plan);
                        const py::object picks = opy::picks_of(constraints);
                        const auto build = [&picks, &plan] {
                            auto calculator = std::make_unique<DecomposedCalculator>();
                            withAlwaysOnConstraints(
                                    opy::apply_constraints([] { return defaultConstraints(); },
                                                           picks),
                                    plan)
                                    .into(*calculator);
                            return calculator;
                        };
                        std::unique_ptr<DecomposedCalculator> first = build();
                        py::gil_scoped_release release;
                        solver.solve(plan, [&first, &build]() {
                            if (first) return std::move(first);
                            py::gil_scoped_acquire gil;
                            return build();
                        });
                        ScoreCalculator::updateShadowVariables(plan);
                    },
                    py::arg("plan"), py::arg("constraints") = py::none());

    // As opy::bind_constraints, except that the picks get profileForbiddenRequestCost on a plan
    // with forbidden requests, as in every solve. Picks without profilePreferredRequestCost are no
    // error here.
    m.def(
            "constraint_costs",
            [](PdpRoutePlan& plan, const py::object& constraints) {
                // The indices only: like calculate_score, this scores a request bound to a vehicle
                // that forbids it as it stands.
                checkProfileRequestIndices(plan);
                DecomposedCalculator objective;
                ConstraintAssembly picks =
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints);
                addAlwaysOnConstraints(picks, plan);
                picks.into(objective);
                return opy::constraint_costs(objective, plan);
            },
            py::arg("plan"), py::arg("constraints") = py::none(),
            "Raw costs of every constraint (one per unit, or one total for a global "
            "constraint), before weight/exponent/offset/level.");
    m.def(
            "list_constraints", [] { return opy::constraint_names(defaultConstraints()); },
            "The constraint names of this use case, in default-assembly order.");
    opy::bind_constraint_info(m, [] { return defaultConstraints(); });

    // A request's two stops go into one vehicle and are taken out together. A request in a group of
    // several is refused, because its group moves together.
    opy::PlacementNames<PdpRoutePlan> names;
    names.noun = "request";
    names.list = [](const PdpRoutePlan& plan, int l) {
        return py::cast(plan.vehicles[static_cast<std::size_t>(l)].id);
    };
    names.pool = [](const PdpRoutePlan& plan) {
        return optimaru::SolutionTraits<PdpRoutePlan>::unassigned_list(plan);
    };
    names.units = [](const PdpRoutePlan& plan) {
        std::vector<opy::PlacementUnit> units;
        for (const Delivery& delivery : plan.deliveries) {
            units.push_back(
                    {py::cast(delivery.id), {delivery.pickupNodeIndex, delivery.dropoffNodeIndex}});
        }
        return units;
    };
    names.refuse = [](const PdpRoutePlan& plan, int u) -> std::string {
        const Delivery& delivery = plan.deliveries[static_cast<std::size_t>(u)];
        if (delivery.groupIndex < 0) return "";
        for (const Delivery& other : plan.deliveries) {
            if (&other != &delivery && other.groupIndex == delivery.groupIndex) {
                return "request '" + delivery.id +
                       "' is in a group of several requests, which move together";
            }
        }
        return "";
    };
    opy::bind_placement_analysis<PdpRoutePlan, Score>(
            m, "plan",
            [](PdpRoutePlan& plan, const py::object& constraints) {
                checkProfileRequestIndices(plan);
                auto objective = std::make_unique<DecomposedCalculator>();
                ConstraintAssembly picks =
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints);
                addAlwaysOnConstraints(picks, plan);
                picks.into(*objective);
                return objective;
            },
            names);
}
