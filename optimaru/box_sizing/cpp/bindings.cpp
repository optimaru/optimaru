// pybind11 bindings for the box-sizing C++ domain.
// The Python extension links the bs::* implementations and imports the
// generic optimaru engine from core/optimaru; the engine itself is not
// modified here.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string / std::optional conversions

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "bs/constraints.hpp"
#include "bs/model/domain.hpp"
#include "bs/score/calculation/score_calculator.hpp"
#include "bs/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// Constraints a build scores beyond the default assembly (optimaru::python::ConstraintExtension,
// constraint_binding.hpp). This repository has none: the header exists only in builds that add
// them.
#if __has_include("bs/ext/constraints.hpp")
#include "bs/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace bs;
namespace opy = optimaru::python;

namespace {

std::string quoted(const std::string& text) { return py::repr(py::str(text)).cast<std::string>(); }

std::string sizeText(std::int64_t length, std::int64_t width, std::int64_t height) {
    return "length=" + std::to_string(length) + ", width=" + std::to_string(width) +
           ", height=" + std::to_string(height);
}

std::string boxRepr(const Box& box) {
    return "Box(id=" + quoted(box.id) + ", " + sizeText(box.length, box.width, box.height) +
           ", max_weight=" + (box.maxWeight ? std::to_string(*box.maxWeight) : "None") +
           ", cost=" + py::repr(py::float_(box.cost)).cast<std::string>() +
           ", required=" + (box.required ? "True" : "False") +
           ", dim_divisor=" + (box.dimDivisor ? std::to_string(*box.dimDivisor) : "None") + ")";
}

std::string parcelRepr(const Parcel& parcel) {
    return "Parcel(id=" + quoted(parcel.id) + ", " +
           sizeText(parcel.length, parcel.width, parcel.height) +
           ", weight=" + std::to_string(parcel.weight) +
           ", quantity=" + std::to_string(parcel.quantity) + ", box=" + std::to_string(parcel.box) +
           ", zone=" + (parcel.zone ? quoted(*parcel.zone) : "None") + ")";
}

std::string rateBreakRepr(const RateBreak& rateBreak) {
    return "RateBreak(max_weight=" + std::to_string(rateBreak.maxWeight) +
           ", price=" + py::repr(py::float_(rateBreak.price)).cast<std::string>() + ")";
}

std::string rateTableRepr(const RateTable& table) {
    std::string text =
            "RateTable(zone=" + (table.zone ? quoted(*table.zone) : "None") + ", breaks=[";
    for (std::size_t i = 0; i < table.breaks.size(); ++i) {
        text += (i > 0 ? ", " : "") + rateBreakRepr(table.breaks[i]);
    }
    return text + "])";
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Box sizing — optimaru engine-backed C++ wrapper exposed to Python";

    opy::bind_score<Score>(m);

    py::class_<Box>(m, "Box", py::module_local())
            .def(py::init([](std::string id, std::int64_t length, std::int64_t width,
                             std::int64_t height, std::optional<std::int64_t> maxWeight,
                             double cost, bool required, std::optional<std::int64_t> dimDivisor) {
                     Box box;
                     box.id = std::move(id);
                     box.length = length;
                     box.width = width;
                     box.height = height;
                     box.maxWeight = maxWeight;
                     box.cost = cost;
                     box.required = required;
                     box.dimDivisor = dimDivisor;
                     return box;
                 }),
                 py::arg("id"), py::arg("length"), py::arg("width"), py::arg("height"),
                 py::arg("max_weight") = py::none(), py::arg("cost") = 0.0,
                 py::arg("required") = false, py::arg("dim_divisor") = py::none())
            .def_readwrite("id", &Box::id)
            .def_readwrite("length", &Box::length)
            .def_readwrite("width", &Box::width)
            .def_readwrite("height", &Box::height)
            .def_readwrite("max_weight", &Box::maxWeight)
            .def_readwrite("cost", &Box::cost)
            .def_readwrite("required", &Box::required)
            .def_readwrite("dim_divisor", &Box::dimDivisor)
            .def("__repr__", &boxRepr);

    py::class_<Parcel>(m, "Parcel", py::module_local())
            .def(py::init([](std::string id, std::int64_t length, std::int64_t width,
                             std::int64_t height, std::int64_t weight, std::int64_t quantity,
                             int box, std::optional<std::string> zone) {
                     Parcel parcel;
                     parcel.id = std::move(id);
                     parcel.length = length;
                     parcel.width = width;
                     parcel.height = height;
                     parcel.weight = weight;
                     parcel.quantity = quantity;
                     parcel.box = box;
                     parcel.zone = std::move(zone);
                     return parcel;
                 }),
                 py::arg("id"), py::arg("length"), py::arg("width"), py::arg("height"),
                 py::arg("weight") = 0, py::arg("quantity") = 1, py::arg("box") = -1,
                 py::arg("zone") = py::none())
            .def_readwrite("id", &Parcel::id)
            .def_readwrite("length", &Parcel::length)
            .def_readwrite("width", &Parcel::width)
            .def_readwrite("height", &Parcel::height)
            .def_readwrite("weight", &Parcel::weight)
            .def_readwrite("quantity", &Parcel::quantity)
            .def_readwrite("zone", &Parcel::zone)
            // The decision variable: index into problem.boxes, -1 == unassigned.
            .def_readwrite("box", &Parcel::box)
            .def("is_assigned", &Parcel::isAssigned)
            .def("__repr__", &parcelRepr);

    py::class_<RateBreak>(m, "RateBreak", py::module_local())
            .def(py::init([](std::int64_t maxWeight, double price) {
                     return RateBreak{maxWeight, price};
                 }),
                 py::arg("max_weight"), py::arg("price"))
            .def_readwrite("max_weight", &RateBreak::maxWeight)
            .def_readwrite("price", &RateBreak::price)
            .def("__repr__", &rateBreakRepr);

    py::class_<RateTable>(m, "RateTable", py::module_local())
            .def(py::init([](std::vector<RateBreak> breaks, std::optional<std::string> zone) {
                     RateTable table;
                     table.zone = std::move(zone);
                     table.breaks = std::move(breaks);
                     return table;
                 }),
                 py::arg("breaks"), py::arg("zone") = py::none())
            .def_readwrite("zone", &RateTable::zone)
            .def_readwrite("breaks", &RateTable::breaks)
            .def("__repr__", &rateTableRepr);

    py::class_<BoxSizingProblem>(m, "BoxSizingProblem", py::module_local())
            .def(py::init([](std::vector<Box> boxes, std::vector<Parcel> parcels,
                             std::optional<int> maxBoxTypes, bool warmStart,
                             std::vector<RateTable> rateTables) {
                     BoxSizingProblem problem;
                     problem.boxes = std::move(boxes);
                     problem.parcels = std::move(parcels);
                     problem.maxBoxTypes = maxBoxTypes;
                     problem.warmStart = warmStart;
                     problem.rateTables = std::move(rateTables);
                     return problem;
                 }),
                 py::arg("boxes"), py::arg("parcels"), py::arg("max_box_types") = py::none(),
                 py::arg("warm_start") = false, py::arg("rate_tables") = std::vector<RateTable>{})
            // NOTE: element access returns copies; use set_assignment for the
            // parcels' boxes. Replacing a list re-validates on the next use.
            .def_property(
                    "boxes", [](const BoxSizingProblem& problem) { return problem.boxes; },
                    [](BoxSizingProblem& problem, std::vector<Box> boxes) {
                        problem.boxes = std::move(boxes);
                        problem.prepared = false;
                    })
            .def_property(
                    "parcels", [](const BoxSizingProblem& problem) { return problem.parcels; },
                    [](BoxSizingProblem& problem, std::vector<Parcel> parcels) {
                        problem.parcels = std::move(parcels);
                        problem.prepared = false;
                    })
            .def_property(
                    "rate_tables",
                    [](const BoxSizingProblem& problem) { return problem.rateTables; },
                    [](BoxSizingProblem& problem, std::vector<RateTable> rateTables) {
                        problem.rateTables = std::move(rateTables);
                        problem.prepared = false;
                    })
            .def_readwrite("max_box_types", &BoxSizingProblem::maxBoxTypes)
            .def_readwrite("warm_start", &BoxSizingProblem::warmStart)
            // No weight fields: weights come only from constraint selections;
            // the defaults are the components' kDefaultWeight, reported by
            // constraint_info().
            .def_readonly("score", &BoxSizingProblem::score)
            .def("box_count", &BoxSizingProblem::boxCount)
            .def("parcel_count", &BoxSizingProblem::parcelCount)
            // Summary getters.
            .def("box_types_used", &BoxSizingProblem::boxTypesUsed)
            .def("void_volume", &BoxSizingProblem::voidVolume)
            .def("fill_ratio", &BoxSizingProblem::fillRatio)
            .def("parcels_per_box", &BoxSizingProblem::parcelsPerBox)
            .def("board_area", &BoxSizingProblem::boardArea)
            .def("billed_weight_per_box", &BoxSizingProblem::billedWeightPerBox)
            .def("shipping_cost_per_box", &BoxSizingProblem::shippingCostPerBox)
            .def("assignment", &BoxSizingProblem::assignment)
            .def(
                    "set_assignment",
                    [](BoxSizingProblem& problem, const std::vector<int>& boxes) {
                        if (boxes.size() != problem.parcels.size())
                            throw py::value_error("assignment length must equal the parcel count");
                        for (std::size_t p = 0; p < boxes.size(); ++p)
                            problem.parcels[p].box = boxes[p];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](BoxSizingProblem& problem, const py::object& constraints) {
                if (constraints.is_none()) return ScoreCalculator::score(problem);
                ScoreCalculator::prepare(problem);
                DecomposedCalculator calculator;
                opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                        .into(calculator);
                calculator.rebuild(problem);
                problem.score = calculator.score();
                return problem.score;
            },
            py::arg("problem"), py::arg("constraints") = py::none(),
            "Full recompute of the score (also stores problem.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            // Share of the steps the built-in strategies leave that may draw one of the moves on
            // the set of sizes: each has one part in four of it, and change and swap share the
            // fourth. 1 = every step the built-in strategies leave.
            .def_readwrite("custom_move_probability", &Solver::Config::custom_move_probability)
            // The moves on the set of sizes (see cpp/bs/move/custom/).
            .def_readwrite("close_box_moves", &Solver::Config::close_box_moves)
            .def_readwrite("open_box_moves", &Solver::Config::open_box_moves)
            .def_readwrite("swap_box_moves", &Solver::Config::swap_box_moves)
            // Late acceptance that starts over from just below its best when
            // it stalls (see cpp/bs/accept/reheating_late_acceptance.hpp).
            .def_readwrite("reheat", &Solver::Config::reheat);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: sets parcel.box and problem.score. The GIL is
            // released so parallel multi-start workers can fire on_new_best.
            .def("solve", py::overload_cast<BoxSizingProblem&>(&Solver::solve), py::arg("problem"),
                 py::call_guard<py::gil_scoped_release>())
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.box_sizing.constraints). The picks replace the defaults;
            // None keeps them. A name may be picked several times: every pick
            // is its own instance with its own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, BoxSizingProblem& problem, const py::object& constraints) {
                        ScoreCalculator::prepare(problem);
                        DecomposedCalculator calculator;
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                                .into(calculator);
                        py::gil_scoped_release release;
                        solver.solve(problem, calculator);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly.
    opy::bind_constraints<BoxSizingProblem>(
            m, "problem", [] { return defaultConstraints(); }, &ScoreCalculator::prepare);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs().
    opy::PlacementNames<BoxSizingProblem> names;
    names.noun = "parcel";
    names.element = [](const BoxSizingProblem& s, int i) {
        return py::cast(s.parcels[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const BoxSizingProblem& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(s.boxes[static_cast<std::size_t>(v)].id);
    };
    opy::bind_placement_analysis<BoxSizingProblem, Score>(
            m, "problem",
            opy::placement_objective<BoxSizingProblem>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &ScoreCalculator::prepare),
            names);
}
