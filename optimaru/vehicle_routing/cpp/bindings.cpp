// pybind11 bindings of the vehicle-routing C++ core.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"
#include "vrp/constraints.hpp"
#include "vrp/model/domain.hpp"
#include "vrp/model/haversine.hpp"
#include "vrp/score/calculation/score_calculator.hpp"
#include "vrp/solver.hpp"

// A build's own constraints (optimaru::python::ConstraintExtension). This repository has none.
#if __has_include("vrp/ext/constraints.hpp")
#include "vrp/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace vrp;
namespace opy = optimaru::python;

namespace {

// Time windows cross to Python as (start, end) tuples.
using WindowList = std::vector<std::pair<Seconds, Seconds>>;

std::vector<TimeWindow> toWindows(const WindowList& windows) {
    std::vector<TimeWindow> out;
    out.reserve(windows.size());
    for (const auto& [start, end] : windows) out.push_back(TimeWindow{start, end});
    return out;
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Vehicle routing: the compiled engine module.";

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

    py::class_<Visit>(m, "Visit", py::module_local())
            .def(py::init([](std::string id, std::string name, int locationIndex, int demand,
                             Seconds minStart, Seconds maxEnd, Seconds service,
                             std::int64_t unassignedPenalty, int groupIndex,
                             std::vector<int> afterVisitIndices, const WindowList& timeWindows,
                             std::vector<int> demands, int pickupVisitIndex, bool reload,
                             bool backhaul) {
                     Visit v;
                     v.id = std::move(id);
                     v.name = std::move(name);
                     v.locationIndex = locationIndex;
                     v.demand = demand;
                     v.minStartTime = minStart;
                     v.maxEndTime = maxEnd;
                     v.serviceDuration = service;
                     v.unassignedPenaltyMinutes = unassignedPenalty;
                     v.groupIndex = groupIndex;
                     v.afterVisitIndices = std::move(afterVisitIndices);
                     v.timeWindows = toWindows(timeWindows);
                     if (!v.timeWindows.empty()) {
                         v.minStartTime = v.timeWindows.front().start;
                         v.maxEndTime = v.timeWindows.back().end;
                     }
                     v.demands = std::move(demands);
                     v.pickupVisitIndex = pickupVisitIndex;
                     v.reload = reload;
                     v.backhaul = backhaul;
                     return v;
                 }),
                 py::arg("id"), py::arg("name"), py::arg("location_index"), py::arg("demand"),
                 py::arg("min_start_time"), py::arg("max_end_time"), py::arg("service_duration"),
                 py::arg("unassigned_penalty_minutes") = Visit::kUnassignedPenaltyAuto,
                 py::arg("group_index") = -1, py::arg("after_visit_indices") = std::vector<int>{},
                 py::arg("time_windows") = WindowList{}, py::arg("demands") = std::vector<int>{},
                 py::arg("pickup_visit_index") = -1, py::arg("reload") = false,
                 py::arg("backhaul") = false,
                 "time_windows: several (start, end) windows in time order, instead of "
                 "min_start_time / max_end_time, which then become the first start and the last "
                 "end. demands: the demand in each extra capacity dimension "
                 "(Vehicle.capacities). pickup_visit_index: the visit of its group where its "
                 "load is picked up, one of after_visit_indices; -1 for the depot. reload: a "
                 "reload stop, where the vehicle starts its next trip. backhaul: a collection "
                 "visit, whose load rides from it to the end of its trip.")
            .def_readwrite("id", &Visit::id)
            .def_readwrite("name", &Visit::name)
            .def_readwrite("location_index", &Visit::locationIndex)
            .def_readwrite("demand", &Visit::demand)
            .def_readwrite("min_start_time", &Visit::minStartTime)
            .def_readwrite("max_end_time", &Visit::maxEndTime)
            .def_readwrite("service_duration", &Visit::serviceDuration)
            .def_readwrite("unassigned_penalty_minutes", &Visit::unassignedPenaltyMinutes)
            .def_readwrite("group_index", &Visit::groupIndex)
            .def_readwrite("after_visit_indices", &Visit::afterVisitIndices)
            .def_property(
                    "time_windows",
                    [](const Visit& v) {
                        WindowList out;
                        for (const TimeWindow& w : v.timeWindows) out.emplace_back(w.start, w.end);
                        return out;
                    },
                    [](Visit& v, const WindowList& windows) { v.timeWindows = toWindows(windows); },
                    "Several (start, end) windows, in time order; empty for the one "
                    "[min_start_time, max_end_time]. A solve sets min_start_time and "
                    "max_end_time from them.")
            .def_readwrite("demands", &Visit::demands,
                           "Demand in each extra capacity dimension (Vehicle.capacities).")
            .def_readwrite("pickup_visit_index", &Visit::pickupVisitIndex,
                           "The visit of its group where this visit's load is picked up (one of "
                           "after_visit_indices); -1 when it is loaded at the depot.")
            .def_readwrite(
                    "reload", &Visit::reload,
                    "A reload stop: the vehicle takes on the depot loads of the visits up to "
                    "its next reload stop here. No demand, no group; optional by default.")
            .def_readwrite("backhaul", &Visit::backhaul,
                           "A backhaul (collection) visit: its load is picked up here and rides "
                           "to the end of its trip (backhaul_order_cost on a vehicle with "
                           "backhauls_last).")
            .def("unassigned_penalty", &Visit::unassignedPenalty,
                 "The medium-level cost charged when this visit is left unrouted.")
            .def_readonly("vehicle_index", &Visit::vehicleIndex)
            .def_readonly("arrival_time", &Visit::arrivalTime);

    py::class_<ProfileVisits>(m, "ProfileVisits", py::module_local())
            .def(py::init([](std::vector<int> forbidden, std::vector<int> preferred) {
                     ProfileVisits entry;
                     entry.forbiddenVisitIndices = std::move(forbidden);
                     entry.preferredVisitIndices = std::move(preferred);
                     return entry;
                 }),
                 py::arg("forbidden_visit_indices") = std::vector<int>{},
                 py::arg("preferred_visit_indices") = std::vector<int>{})
            .def_readwrite("forbidden_visit_indices", &ProfileVisits::forbiddenVisitIndices)
            .def_readwrite("preferred_visit_indices", &ProfileVisits::preferredVisitIndices);

    py::class_<Break>(m, "Break", py::module_local())
            .def(py::init([](Seconds earliestStart, Seconds latestStart, Seconds duration) {
                     return Break{earliestStart, latestStart, duration};
                 }),
                 py::arg("earliest_start"), py::arg("latest_start"), py::arg("duration"))
            .def_readwrite("earliest_start", &Break::earliestStart)
            .def_readwrite("latest_start", &Break::latestStart)
            .def_readwrite("duration", &Break::duration);

    py::class_<Vehicle>(m, "Vehicle", py::module_local())
            .def(py::init([](std::string id, int capacity, int startLocationIndex,
                             Seconds departureTime, Seconds maxTravelTime, Seconds maxRouteDuration,
                             Seconds maxEndTime, int maxStops, double minLoadRatio,
                             double fixedCost, double maxRouteRadiusMeters, int endLocationIndex,
                             int profileIndex, int profileVisitsIndex, std::vector<int> capacities,
                             std::vector<Break> breaks, double unitDistanceCost,
                             bool backhaulsLast) {
                     Vehicle v;
                     v.id = std::move(id);
                     v.capacity = capacity;
                     v.startLocationIndex = startLocationIndex;
                     v.endLocationIndex = endLocationIndex;
                     v.profileIndex = profileIndex;
                     v.profileVisitsIndex = profileVisitsIndex;
                     v.departureTime = departureTime;
                     v.maxTravelTime = maxTravelTime;
                     v.maxRouteDuration = maxRouteDuration;
                     v.maxEndTime = maxEndTime;
                     v.maxStops = maxStops;
                     v.minLoadRatio = minLoadRatio;
                     v.fixedCost = fixedCost;
                     v.maxRouteRadiusMeters = maxRouteRadiusMeters;
                     v.unitDistanceCost = unitDistanceCost;
                     v.capacities = std::move(capacities);
                     v.breaks = std::move(breaks);
                     v.backhaulsLast = backhaulsLast;
                     return v;
                 }),
                 py::arg("id"), py::arg("capacity"), py::arg("start_location_index"),
                 py::arg("departure_time") = 0, py::arg("max_travel_time") = 0,
                 py::arg("max_route_duration") = 0, py::arg("max_end_time") = 0,
                 py::arg("max_stops") = 0, py::arg("min_load_ratio") = 0.0,
                 py::arg("fixed_cost") = 0.0, py::arg("max_route_radius_meters") = 0.0,
                 py::arg("end_location_index") = -1, py::arg("profile_index") = 0,
                 py::arg("profile_visits_index") = -1, py::arg("capacities") = std::vector<int>{},
                 py::arg("breaks") = std::vector<Break>{}, py::arg("unit_distance_cost") = 1.0,
                 py::arg("backhauls_last") = false)
            .def_readwrite("id", &Vehicle::id)
            .def_readwrite("capacity", &Vehicle::capacity)
            .def_readwrite("start_location_index", &Vehicle::startLocationIndex)
            .def_readwrite("end_location_index", &Vehicle::endLocationIndex,
                           "Where the route ends; -1 for an open route (the default), which "
                           "ends at its last visit.")
            .def_readwrite("profile_index", &Vehicle::profileIndex,
                           "Which of the plan's matrices the vehicle drives on.")
            .def_readwrite("profile_visits_index", &Vehicle::profileVisitsIndex,
                           "Which entry of the plan's profile_visits says what the vehicle may "
                           "serve; -1 for none.")
            .def_readwrite("departure_time", &Vehicle::departureTime)
            .def_readwrite("max_travel_time", &Vehicle::maxTravelTime)
            .def_readwrite("max_route_duration", &Vehicle::maxRouteDuration)
            .def_readwrite("max_end_time", &Vehicle::maxEndTime)
            .def_readwrite("max_stops", &Vehicle::maxStops)
            .def_readwrite("min_load_ratio", &Vehicle::minLoadRatio)
            .def_readwrite("fixed_cost", &Vehicle::fixedCost)
            .def_readwrite("max_route_radius_meters", &Vehicle::maxRouteRadiusMeters)
            .def_readwrite("unit_distance_cost", &Vehicle::unitDistanceCost,
                           "What one driving meter costs in travel_distance_cost (1.0 by default).")
            .def_readwrite("capacities", &Vehicle::capacities,
                           "Extra capacity dimensions beside capacity, against Visit.demands "
                           "(vehicle_capacities_cost); every vehicle lists as many.")
            .def_readwrite("breaks", &Vehicle::breaks,
                           "The driver's breaks, in the order they are taken (vehicle_break_cost).")
            .def_readwrite("backhauls_last", &Vehicle::backhaulsLast,
                           "A rear-loaded vehicle: in each trip its backhaul visits come after "
                           "the visits that deliver a depot load (backhaul_order_cost).")
            .def_readonly("break_start_times", &Vehicle::breakStartTimes,
                          "Per break, when it starts; -1 when the route does not take it.")
            .def_readonly("break_positions", &Vehicle::breakPositions,
                          "Per break, how many of the route's visits come before it; -1 when "
                          "the route does not take it.")
            .def_readwrite("visit_indices", &Vehicle::visitIndices);

    using OptionalMatrices = std::optional<std::vector<std::optional<Matrix>>>;
    py::class_<VehicleRoutePlan>(m, "VehicleRoutePlan", py::module_local())
            .def(py::init([](std::string name, std::vector<Location> locations,
                             std::vector<Vehicle> vehicles, std::vector<Visit> visits,
                             OptionalMatrices durations, OptionalMatrices distances,
                             std::vector<ProfileVisits> profileVisits) {
                     VehicleRoutePlan plan;
                     plan.name = std::move(name);
                     plan.locations = std::move(locations);
                     for (std::size_t i = 0; i < plan.locations.size(); ++i)
                         plan.locations[i].index = static_cast<int>(i);
                     plan.vehicles = std::move(vehicles);
                     plan.visits = std::move(visits);
                     plan.profileVisits = std::move(profileVisits);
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
                                 // A negative leg would break the lateness previews, which take a
                                 // route's finish time as its latest.
                                 for (const auto& row : *matrix) {
                                     for (const std::int64_t value : row) {
                                         if (value < 0)
                                             throw std::invalid_argument(
                                                     std::string(what) +
                                                     " values must be non-negative");
                                     }
                                 }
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
                     checkProfileVisits(plan);
                     // Every solve and score checks again, because `vehicles` can be assigned
                     // afterwards.
                     checkSchedulesAndLoads(plan);
                     return plan;
                 }),
                 py::arg("name"), py::arg("locations"), py::arg("vehicles"), py::arg("visits"),
                 py::arg("durations") = py::none(), py::arg("distances") = py::none(),
                 py::arg("profile_visits") = std::vector<ProfileVisits>{},
                 "Profiles: as many as the longer of durations / distances lists (one at "
                 "least); a matrix not given is filled from the coordinates. profile_visits: "
                 "what each kind of vehicle may not serve or is preferred for, named by "
                 "Vehicle.profile_visits_index.")
            .def_readonly("name", &VehicleRoutePlan::name)
            .def_readonly("locations", &VehicleRoutePlan::locations)
            .def_readwrite("vehicles", &VehicleRoutePlan::vehicles)
            .def_readonly("visits", &VehicleRoutePlan::visits)
            .def_readonly("profile_visits", &VehicleRoutePlan::profileVisits)
            .def_readwrite("unassigned_visit_indices", &VehicleRoutePlan::unassignedVisitIndices)
            .def("rebuild_unassigned_pool", &VehicleRoutePlan::rebuildUnassignedPool,
                 "Recompute unassigned_visit_indices from the current routes.")
            .def_readonly("score", &VehicleRoutePlan::score)
            .def_property_readonly(
                    "profile_count",
                    [](const VehicleRoutePlan& plan) { return plan.durationMatrices.size(); })
            .def(
                    "driving_time",
                    [](const VehicleRoutePlan& plan, int from, int to, int profile) {
                        return plan.durationMatrices.at(static_cast<std::size_t>(profile))
                                .get()
                                .at(static_cast<std::size_t>(from))
                                .at(static_cast<std::size_t>(to));
                    },
                    py::arg("from_location"), py::arg("to_location"), py::arg("profile") = 0,
                    "Driving seconds between two location indices in a profile.")
            .def(
                    "driving_distance",
                    [](const VehicleRoutePlan& plan, int from, int to, int profile) {
                        return plan.distanceMatrices.at(static_cast<std::size_t>(profile))
                                .get()
                                .at(static_cast<std::size_t>(from))
                                .at(static_cast<std::size_t>(to));
                    },
                    py::arg("from_location"), py::arg("to_location"), py::arg("profile") = 0,
                    "Driving meters between two location indices in a profile.")
            .def("routes",
                 [](const VehicleRoutePlan& plan) {
                     py::dict out;
                     for (const Vehicle& v : plan.vehicles) {
                         py::list route;
                         for (int i : v.visitIndices)
                             route.append(plan.visits.at(static_cast<std::size_t>(i)).id);
                         out[py::str(v.id)] = route;
                     }
                     return out;
                 })
            .def("unassigned_visit_ids", [](const VehicleRoutePlan& plan) {
                py::list out;
                for (int i : plan.unassignedVisitIndices)
                    out.append(plan.visits.at(static_cast<std::size_t>(i)).id);
                return out;
            });

    m.def(
            "calculate_score", [](VehicleRoutePlan& plan) { return calculateScore(plan); },
            py::arg("plan"),
            "Recompute the derived fields (vehicle_index, arrival_time) and the "
            "hard / medium / soft score (also stores plan.score). The score is the "
            "one solve(plan) stores: the default constraints (get_constraints()).");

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
            .def_readwrite("strategies.ejection_chain_weight",
                           &Solver::Config::ejection_chain_weight)
            .def_readwrite("strategies.ejection_chain_max_steps",
                           &Solver::Config::ejection_chain_max_steps)
            .def_readwrite("strategies.ejection_chain_candidate_lists",
                           &Solver::Config::ejection_chain_candidate_lists)
            .def_readwrite("strategies.ejection_chain_max_evaluations",
                           &Solver::Config::ejection_chain_max_evaluations)
            .def_readwrite("strategies.iterated_local_search_weight",
                           &Solver::Config::iterated_local_search_weight)
            .def_readwrite("strategies.iterated_local_search_min_ruin",
                           &Solver::Config::iterated_local_search_min_ruin)
            .def_readwrite("strategies.iterated_local_search_max_ruin",
                           &Solver::Config::iterated_local_search_max_ruin)
            .def_readwrite("strategies.iterated_local_search_max_segment",
                           &Solver::Config::iterated_local_search_max_segment)
            .def_readwrite("strategies.iterated_local_search_max_evaluations",
                           &Solver::Config::iterated_local_search_max_evaluations)
            .def_readwrite("strategies.iterated_local_search_near",
                           &Solver::Config::iterated_local_search_near)
            .def_readwrite("strategies.descent_weight", &Solver::Config::descent_weight)
            .def_readwrite("strategies.descent_max_sweeps", &Solver::Config::descent_max_sweeps)
            .def_readwrite("strategies.granular_descent", &Solver::Config::granular_descent)
            .def_readwrite("strategies.granular_descent_max_segment",
                           &Solver::Config::granular_descent_max_segment)
            .def_readwrite("strategies.granular_descent_candidate_routes",
                           &Solver::Config::granular_descent_candidate_routes)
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
            .def_readwrite("selection.driving_time_nearby_wait_weight",
                           &Solver::Config::driving_time_nearby_wait_weight)
            .def_readwrite("selection.driving_time_nearby_late_weight",
                           &Solver::Config::driving_time_nearby_late_weight)
            .def_readwrite("acceptance.adaptive_penalty", &Solver::Config::adaptive_penalty)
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
            .def_readwrite("ruin_recreate.group_ruin", &Solver::Config::group_ruin_recreate)
            .def_property(
                    "ruin_recreate.group_ruin_max_visits",
                    [](const Solver::Config& c) { return c.group_ruin_max_visits; },
                    [](Solver::Config& c, int count) {
                        if (count < 0) {
                            throw py::value_error(
                                    "ruin_recreate.group_ruin_max_visits must not be negative");
                        }
                        c.group_ruin_max_visits = count;
                    })
            .def_readwrite("ruin_recreate.regret_k", &Solver::Config::regret_k)
            .def_readwrite("ruin_recreate.blink_rate", &Solver::Config::blink_rate);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            .def(
                    "solve", [](Solver& solver, VehicleRoutePlan& plan) { solver.solve(plan); },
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
                    [](Solver& solver, VehicleRoutePlan& plan, const py::object& constraints) {
                        checkProfileVisits(plan);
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

    // As opy::bind_constraints, except that the picks get profileForbiddenVisitCost on a plan with
    // forbidden visits, as in every solve. Picks without profilePreferredVisitCost are no error
    // here. The plan is checked first, because the components use its lists as indices.
    m.def(
            "constraint_costs",
            [](VehicleRoutePlan& plan, const py::object& constraints) {
                checkVisitGroups(plan);
                checkProfileVisits(plan);
                checkSchedulesAndLoads(plan);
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

    // A visit in a group of two or more is refused: placing it without the rest of its group makes
    // no sense.
    opy::PlacementNames<VehicleRoutePlan> names;
    names.noun = "visit";
    names.element = [](const VehicleRoutePlan& plan, int i) {
        return py::cast(plan.visits[static_cast<std::size_t>(i)].id);
    };
    names.list = [](const VehicleRoutePlan& plan, int l) {
        return py::cast(plan.vehicles[static_cast<std::size_t>(l)].id);
    };
    names.pool = [](const VehicleRoutePlan& plan) {
        return optimaru::SolutionTraits<VehicleRoutePlan>::unassigned_list(plan);
    };
    names.refuse = [](const VehicleRoutePlan& plan, int i) -> std::string {
        const Visit& visit = plan.visits[static_cast<std::size_t>(i)];
        if (visit.reload) {
            return "visit '" + visit.id + "' is a reload stop, which the solver places";
        }
        const int group = visit.groupIndex;
        if (group < 0) return "";
        for (std::size_t j = 0; j < plan.visits.size(); ++j) {
            if (static_cast<int>(j) != i && plan.visits[j].groupIndex == group) {
                return "visit '" + plan.visits[static_cast<std::size_t>(i)].id +
                       "' is in a group of several visits, which move together";
            }
        }
        return "";
    };
    opy::bind_placement_analysis<VehicleRoutePlan, Score>(
            m, "plan",
            [](VehicleRoutePlan& plan, const py::object& constraints) {
                checkVisitGroups(plan);
                checkProfileVisits(plan);
                checkSchedulesAndLoads(plan);
                auto objective = std::make_unique<DecomposedCalculator>();
                ConstraintAssembly picks =
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints);
                addAlwaysOnConstraints(picks, plan);
                picks.into(*objective);
                return objective;
            },
            names);
}
