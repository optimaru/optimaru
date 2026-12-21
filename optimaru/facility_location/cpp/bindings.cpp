// pybind11 bindings for the facility-location C++ domain wrappers.
// The Python extension links the existing fl::* implementations and imports
// the generic optimaru engine from core/optimaru; the engine itself
// is not modified here.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string conversions

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "fl/constraints.hpp"
#include "fl/model/domain.hpp"
#include "fl/score/calculation/score_calculator.hpp"
#include "fl/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// Constraints a build scores beyond the default assembly (optimaru::python::ConstraintExtension,
// constraint_binding.hpp). This repository has none: the header exists only in builds that add
// them.
#if __has_include("fl/ext/constraints.hpp")
#include "fl/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace fl;
namespace opy = optimaru::python;

namespace {

// Drops the prepared matrices and builds them again from the inputs as they are now:
// Python may have changed consumers, facilities, weights or distances since the last
// score, and the C++ `prepared` flag cannot see that. O(consumers x facilities).
void fresh(FacilityLocationProblem& problem) {
    problem.prepared = false;
    ScoreCalculator::prepare(problem);
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Facility location — optimaru engine-backed C++ wrapper "
            "exposed to Python";

    opy::bind_score<Score>(m);

    py::class_<Location>(m, "Location", py::module_local())
            .def(py::init([](double latitude, double longitude) {
                     Location location;
                     location.latitude = latitude;
                     location.longitude = longitude;
                     return location;
                 }),
                 py::arg("latitude"), py::arg("longitude"))
            .def_readwrite("latitude", &Location::latitude)
            .def_readwrite("longitude", &Location::longitude)
            // Meters: ceil(Euclidean degrees * 111 km).
            .def("distance_to", &Location::distanceTo, py::arg("other"));

    py::class_<Facility>(m, "Facility", py::module_local())
            .def(py::init([](std::string id, Location location, std::int64_t setupCost,
                             std::int64_t capacity) {
                     Facility facility;
                     facility.id = std::move(id);
                     facility.location = location;
                     facility.setupCost = setupCost;
                     facility.capacity = capacity;
                     return facility;
                 }),
                 py::arg("id"), py::arg("location"), py::arg("setup_cost"), py::arg("capacity"))
            .def_readwrite("id", &Facility::id)
            .def_readwrite("location", &Facility::location)
            .def_readwrite("setup_cost", &Facility::setupCost)
            .def_readwrite("capacity", &Facility::capacity);

    py::class_<Consumer>(m, "Consumer", py::module_local())
            .def(py::init([](std::string id, Location location, std::int64_t demand,
                             double distanceWeight) {
                     Consumer consumer;
                     consumer.id = std::move(id);
                     consumer.location = location;
                     consumer.demand = demand;
                     consumer.distanceWeight = distanceWeight;
                     return consumer;
                 }),
                 py::arg("id"), py::arg("location"), py::arg("demand"),
                 py::arg("distance_weight") = 1.0)
            .def_readwrite("id", &Consumer::id)
            .def_readwrite("location", &Consumer::location)
            .def_readwrite("demand", &Consumer::demand)
            // Cost of one meter of this consumer's distance in distance_from_facility_cost.
            .def_readwrite("distance_weight", &Consumer::distanceWeight)
            // The decision variable: index into problem.facilities, -1 ==
            // unassigned.
            .def_readwrite("facility", &Consumer::facility)
            .def("is_assigned", &Consumer::isAssigned);

    py::class_<FacilityLocationProblem>(m, "FacilityLocationProblem", py::module_local())
            .def(py::init([](std::vector<Facility> facilities, std::vector<Consumer> consumers,
                             Location southWestCorner, Location northEastCorner,
                             std::vector<std::vector<std::int64_t>> distances) {
                     FacilityLocationProblem problem;
                     problem.facilities = std::move(facilities);
                     problem.consumers = std::move(consumers);
                     problem.southWestCorner = southWestCorner;
                     problem.northEastCorner = northEastCorner;
                     problem.distances = std::move(distances);
                     return problem;
                 }),
                 py::arg("facilities"), py::arg("consumers"),
                 py::arg("south_west_corner") = Location{-90.0, -180.0},
                 py::arg("north_east_corner") = Location{90.0, 180.0},
                 py::arg("distances") = std::vector<std::vector<std::int64_t>>{})
            // NOTE: element access returns copies; use set_assignment for bulk
            // facility writes. Every Python entry point that scores (calculate_score,
            // Solver.solve, solve_with_constraints, constraint_costs) rebuilds the
            // prepared matrices first (`fresh`), so inputs changed in any way since
            // the last score are always the ones used.
            .def_readwrite("facilities", &FacilityLocationProblem::facilities)
            .def_readwrite("consumers", &FacilityLocationProblem::consumers)
            .def_readwrite("south_west_corner", &FacilityLocationProblem::southWestCorner)
            .def_readwrite("north_east_corner", &FacilityLocationProblem::northEastCorner)
            // Consumer-major meters (empty = Euclidean); reading it returns a copy, so
            // assign the whole matrix. Checked (checkDistances) when the problem is
            // scored and by total_distance_meters.
            .def_readwrite("distances", &FacilityLocationProblem::distances)
            // No weight fields: weights come only from
            // constraint selections; the defaults are the components'
            // kDefaultWeight, reported by constraint_info().
            .def_readonly("score", &FacilityLocationProblem::score)
            .def("facility_count", &FacilityLocationProblem::facilityCount)
            .def("consumer_count", &FacilityLocationProblem::consumerCount)
            // Summary getters.
            .def("total_cost", &FacilityLocationProblem::totalCost)
            .def("potential_cost", &FacilityLocationProblem::potentialCost)
            .def("total_distance_meters", &FacilityLocationProblem::totalDistanceMeters)
            .def("used_facility_count", &FacilityLocationProblem::usedFacilityCount)
            // Convenience: the current facility per consumer (the solution).
            .def("assignment",
                 [](const FacilityLocationProblem& problem) {
                     std::vector<int> a;
                     a.reserve(problem.consumers.size());
                     for (const Consumer& consumer : problem.consumers)
                         a.push_back(consumer.facility);
                     return a;
                 })
            // Bulk write of the decision variable (consumer access via
            // .consumers returns copies, so per-consumer writes would be lost).
            .def(
                    "set_assignment",
                    [](FacilityLocationProblem& problem, const std::vector<int>& a) {
                        if (a.size() != problem.consumers.size())
                            throw py::value_error(
                                    "assignment length must equal the consumer count");
                        const int count = problem.facilityCount();
                        for (std::size_t i = 0; i < a.size(); ++i) {
                            if (a[i] < -1 || a[i] >= count)
                                throw py::value_error("consumer " + problem.consumers[i].id +
                                                      ": facility " + std::to_string(a[i]) +
                                                      " is out of range -1.." +
                                                      std::to_string(count - 1));
                        }
                        for (std::size_t i = 0; i < a.size(); ++i)
                            problem.consumers[i].facility = a[i];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](FacilityLocationProblem& problem) {
                fresh(problem);
                return ScoreCalculator::score(problem);
            },
            py::arg("problem"), "Full recompute of the score (also stores problem.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            // Nearby selection over consumers (geo distance): swap-partner bias
            // and LNS related-ruin upgrade. probability 0 = off.
            .def_readwrite("nearby_probability", &Solver::Config::nearby_probability)
            .def_readwrite("nearby_size", &Solver::Config::nearby_size)
            // Guided change-move targets from each consumer's k nearest
            // facilities. probability 0 = off.
            .def_readwrite("value_recommender_probability",
                           &Solver::Config::value_recommender_probability)
            .def_readwrite("value_recommender_keep", &Solver::Config::value_recommender_keep)
            // Assignment best-improvement descent strategy weight. 0 = off.
            .def_readwrite("descent_weight", &Solver::Config::descent_weight)
            // Share of the steps the built-in strategies leave that may draw a macro move
            // (CloseFacilityMove, SwapFacilityMove). 1 = every step the built-in strategies leave;
            // a solve in stages draws them on a tenth of it from the first restart on.
            .def_readwrite("custom_move_probability", &Solver::Config::custom_move_probability)
            // CloseFacilityMove: the domain macro move that takes one facility
            // out of service in a single step (see cpp/fl/solver.cpp).
            .def_readwrite("close_facility_moves", &Solver::Config::close_facility_moves)
            .def_readwrite("close_facility_keep", &Solver::Config::close_facility_keep)
            .def_readwrite("close_facility_migrate_probability",
                           &Solver::Config::close_facility_migrate_probability)
            // SwapFacilityMove: open a closed facility and close the one that
            // serves its surroundings in one step (see cpp/fl/solver.cpp).
            .def_readwrite("swap_facility_moves", &Solver::Config::swap_facility_moves)
            // OpenFacilityMove: open a closed facility and pull the consumers
            // nearer to it (see cpp/fl/move/custom/open_facility_move.hpp). Off by default.
            .def_readwrite("open_facility_moves", &Solver::Config::open_facility_moves);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: sets consumer.facility and problem.score. The GIL
            // is released so parallel multi-start workers can fire on_new_best.
            .def(
                    "solve",
                    [](Solver& solver, FacilityLocationProblem& problem) {
                        fresh(problem);
                        py::gil_scoped_release release;
                        solver.solve(problem);
                    },
                    py::arg("problem"))
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.facility_location.constraints). The picks replace the defaults;
            // None keeps them. A name may be picked several times: every pick is
            // its own instance (a fresh copy of the default component) with its
            // own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, FacilityLocationProblem& problem,
                       const py::object& constraints) {
                        fresh(problem);
                        DecomposedCalculator calculator;
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                                .into(calculator);
                        py::gil_scoped_release release;
                        solver.solve(problem, calculator);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly.
    opy::bind_constraints<FacilityLocationProblem>(
            m, "problem", [] { return defaultConstraints(); }, &fresh);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs().
    opy::PlacementNames<FacilityLocationProblem> names;
    names.noun = "consumer";
    names.element = [](const FacilityLocationProblem& s, int i) {
        return py::cast(s.consumers[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const FacilityLocationProblem& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(s.facilities[static_cast<std::size_t>(v)].id);
    };
    opy::bind_placement_analysis<FacilityLocationProblem, Score>(
            m, "problem",
            opy::placement_objective<FacilityLocationProblem>([] { return defaultConstraints(); },
                                                              &fresh),
            names);
}
