#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::optional conversions

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mc/constraints.hpp"
#include "mc/model/domain.hpp"
#include "mc/score/calculation/score_calculator.hpp"
#include "mc/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace mc;
namespace opy = optimaru::python;

namespace {

// Throws unless there is one side per vertex, each -1, 0 or 1. `what` names the field in errors.
void requireSides(const MaxCutProblem& problem, const std::vector<int>& sides, const char* what) {
    if (sides.size() != problem.vertexIds.size()) {
        throw py::value_error(std::string(what) + " length must equal the vertex count (" +
                              std::to_string(problem.vertexIds.size()) + "), not " +
                              std::to_string(sides.size()));
    }
    for (std::size_t v = 0; v < sides.size(); ++v) {
        if (sides[v] < kUnassigned || sides[v] >= kSideCount) {
            throw py::value_error("vertex '" + problem.vertexIds[v] + "': " + what +
                                  " must be -1, 0 or 1, not " + std::to_string(sides[v]));
        }
    }
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Max-Cut — optimaru engine-backed C++ wrapper exposed to Python";

    // module_local: the server loads several use cases whose classes share names (Score, Settings,
    // Solver).
    opy::bind_score<Score>(m);

    py::class_<Edge>(m, "Edge", py::module_local())
            .def(py::init([](int source, int target, std::int64_t weight) {
                     return Edge{source, target, weight};
                 }),
                 py::arg("source"), py::arg("target"), py::arg("weight") = 1)
            .def_readwrite("source", &Edge::source)
            .def_readwrite("target", &Edge::target)
            .def_readwrite("weight", &Edge::weight);

    py::class_<VertexPair>(m, "VertexPair", py::module_local())
            .def(py::init([](int first, int second) { return VertexPair{first, second}; }),
                 py::arg("first"), py::arg("second"))
            .def_readwrite("first", &VertexPair::first)
            .def_readwrite("second", &VertexPair::second);

    py::class_<MaxCutProblem>(m, "MaxCutProblem", py::module_local())
            .def(py::init([](std::vector<std::string> vertexIds, std::vector<Edge> edges,
                             std::optional<std::vector<int>> fixedSide,
                             std::vector<VertexPair> samePairs,
                             std::vector<VertexPair> differentPairs, std::optional<int> minSize,
                             std::optional<int> max_size, std::optional<std::vector<int>> side,
                             bool warmStart) {
                     MaxCutProblem problem;
                     problem.vertexIds = std::move(vertexIds);
                     problem.edges = std::move(edges);
                     problem.fixedSide =
                             fixedSide ? std::move(*fixedSide)
                                       : std::vector<int>(problem.vertexIds.size(), kUnassigned);
                     requireSides(problem, problem.fixedSide, "fixed_side");
                     problem.samePartitionPairs = std::move(samePairs);
                     problem.differentPartitionPairs = std::move(differentPairs);
                     problem.minPartitionSize = minSize;
                     problem.maxPartitionSize = max_size;
                     problem.side = side ? std::move(*side)
                                         : std::vector<int>(problem.vertexIds.size(), kUnassigned);
                     requireSides(problem, problem.side, "side");
                     problem.warmStart = warmStart;
                     return problem;
                 }),
                 py::arg("vertex_ids"), py::arg("edges") = std::vector<Edge>{},
                 py::arg("fixed_side") = py::none(),
                 py::arg("same_partition_pairs") = std::vector<VertexPair>{},
                 py::arg("different_partition_pairs") = std::vector<VertexPair>{},
                 py::arg("min_partition_size") = py::none(),
                 py::arg("max_partition_size") = py::none(), py::arg("side") = py::none(),
                 py::arg("warm_start") = false)
            .def_readwrite("vertex_ids", &MaxCutProblem::vertexIds)
            .def_readwrite("edges", &MaxCutProblem::edges)
            .def_readwrite("fixed_side", &MaxCutProblem::fixedSide)
            .def_readwrite("same_partition_pairs", &MaxCutProblem::samePartitionPairs)
            .def_readwrite("different_partition_pairs", &MaxCutProblem::differentPartitionPairs)
            .def_readwrite("min_partition_size", &MaxCutProblem::minPartitionSize)
            .def_readwrite("max_partition_size", &MaxCutProblem::maxPartitionSize)
            .def_readwrite("warm_start", &MaxCutProblem::warmStart)
            // No weight fields: weights come from the constraint selection (defaults:
            // constraint_info()).
            .def_readonly("score", &MaxCutProblem::score)
            .def_readonly("scored", &MaxCutProblem::scored)
            .def("vertex_count", &MaxCutProblem::vertexCount)
            .def("cut_weight", &MaxCutProblem::cutWeight)
            .def("total_edge_weight", &MaxCutProblem::totalEdgeWeight)
            .def(
                    "side_size",
                    [](const MaxCutProblem& problem, int side) {
                        if (side < 0 || side >= kSideCount)
                            throw py::value_error("side must be 0 or 1, not " +
                                                  std::to_string(side));
                        return problem.sideSize(side);
                    },
                    py::arg("side"))
            .def("is_exact_size", &MaxCutProblem::exactSize)
            .def("is_complete", &MaxCutProblem::isComplete)
            .def("assignment", [](const MaxCutProblem& problem) { return problem.side; })
            .def(
                    "set_assignment",
                    [](MaxCutProblem& problem, const std::vector<int>& sides) {
                        requireSides(problem, sides, "side");
                        problem.side = sides;
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](MaxCutProblem& problem) { return ScoreCalculator::score(problem); },
            py::arg("problem"),
            "Full recompute of the score at the default constraints (also "
            "stores problem.score and sets problem.scored). Unassigned vertices "
            "(-1) follow the C++ rule: in no side.");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            // Weight of the best-improvement descent. 0 = off.
            .def_readwrite("descent_weight", &Solver::Config::descent_weight);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<MaxCutProblem&>(&Solver::solve), py::arg("problem"),
                 py::call_guard<py::gil_scoped_release>())
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, MaxCutProblem& problem, const py::object& constraints) {
                        opy::solve_with_constraints(
                                solver, problem, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    opy::bind_constraints<MaxCutProblem>(
            m, "problem", [] { return defaultConstraints(); }, &ScoreCalculator::prepare);

    // A vertex is named by its id, a value is its side.
    opy::PlacementNames<MaxCutProblem> names;
    names.noun = "vertex";
    names.element = [](const MaxCutProblem& s, int i) {
        return py::cast(s.vertexIds[static_cast<std::size_t>(i)]);
    };
    names.value = [](const MaxCutProblem& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(v);
    };
    opy::bind_placement_analysis<MaxCutProblem, Score>(m, "problem",
                                                       opy::placement_objective<MaxCutProblem>(
                                                               [] {
                                                                   {
                                                                       return defaultConstraints();
                                                                   }
                                                               },
                                                               &ScoreCalculator::prepare),
                                                       names);
}
