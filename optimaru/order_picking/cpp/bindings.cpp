// pybind11 bindings for the order-picking C++ core.
// Wraps the existing op::* use case (op/ beside this file) without modifying it: one
// solver, one module (optimaru.order_picking._core). The generic optimaru engine is
// imported header-only from core/optimaru.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string conversions

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "op/constraints.hpp"
#include "op/model/demo_data.hpp"
#include "op/model/domain.hpp"
#include "op/model/layout.hpp"
#include "op/score/calculation/incremental_calculator.hpp"
#include "op/score/calculation/score_calculator.hpp"
#include "op/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// Constraints a build scores beyond the default assembly (optimaru::python::ConstraintExtension,
// constraint_binding.hpp). This repository has none: the header exists only in builds that add
// them.
#if __has_include("op/ext/constraints.hpp")
#include "op/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace op;
namespace opy = optimaru::python;

PYBIND11_MODULE(_core, m) {
    m.doc() = "Order picking — C++ core exposed to Python";

    opy::bind_score<Score>(m);

    py::enum_<Side>(m, "Side", py::module_local())
            .value("LEFT", Side::LEFT)
            .value("RIGHT", Side::RIGHT);

    py::class_<WarehouseLocation>(m, "WarehouseLocation", py::module_local())
            // A grid location. Whether it is inside the grid is the solution's
            // to say, which knows the warehouse (OrderPickingSolution, solve).
            .def(py::init([](int column, int shelvingRow, Side side, int row) {
                     if (column < 0) throw py::value_error("column must not be negative");
                     if (shelvingRow < 0)
                         throw py::value_error("shelving_row must not be negative");
                     if (row < 0) throw py::value_error("row must not be negative");
                     WarehouseLocation location;
                     location.column = column;
                     location.shelvingRow = shelvingRow;
                     location.side = side;
                     location.row = row;
                     return location;
                 }),
                 py::arg("column"), py::arg("shelving_row"), py::arg("side"), py::arg("row"))
            .def_readonly("column", &WarehouseLocation::column)
            .def_readonly("shelving_row", &WarehouseLocation::shelvingRow)
            .def_readonly("side", &WarehouseLocation::side)
            .def_readonly("row", &WarehouseLocation::row)
            // The index of a named location (Warehouse.location(id)); -1 on a grid.
            .def_property_readonly("index", [](const WarehouseLocation& l) { return l.node; })
            // The shelving id of a grid location, e.g. "(A,1)".
            .def_property_readonly("shelving_id", &WarehouseLocation::shelvingId)
            .def("__repr__", [](const WarehouseLocation& l) {
                if (l.node >= 0)
                    return "<WarehouseLocation named, index " + std::to_string(l.node) + ">";
                return "<WarehouseLocation " + l.shelvingId() +
                       (l.side == Side::LEFT ? " LEFT" : " RIGHT") + " row " +
                       std::to_string(l.row) + ">";
            });

    py::class_<Warehouse>(m, "Warehouse", py::module_local())
            .def(py::init(&makeGridWarehouse),
                 py::arg("column_count") = Warehouse::DEFAULT_COLUMN_COUNT,
                 py::arg("shelving_row_count") = Warehouse::DEFAULT_SHELVING_ROW_COUNT,
                 py::arg("shelving_width") = Warehouse::DEFAULT_SHELVING_WIDTH,
                 py::arg("shelving_height") = Warehouse::DEFAULT_SHELVING_HEIGHT,
                 py::arg("shelving_padding") = Warehouse::DEFAULT_SHELVING_PADDING)
            .def_static("from_distances", &makeNamedWarehouse, py::arg("location_ids"),
                        py::arg("distances"),
                        "A warehouse of named locations: distances[i][j] is the whole meters "
                        "from location_ids[i] to location_ids[j].")
            // The limits of a layout (optimaru.order_picking.models reads them).
            .def_readonly_static("MAX_COLUMN_COUNT", &Warehouse::MAX_COLUMN_COUNT)
            .def_readonly_static("MAX_SHELVING_ROW_COUNT", &Warehouse::MAX_SHELVING_ROW_COUNT)
            .def_readonly_static("MAX_SHELVING_SIZE", &Warehouse::MAX_SHELVING_SIZE)
            .def_readonly_static("MAX_DISTANCE", &Warehouse::MAX_DISTANCE)
            .def_readonly_static("MAX_LOCATIONS", &Warehouse::MAX_LOCATIONS)
            .def_property_readonly("is_grid", &Warehouse::isGrid)
            .def_readonly("column_count", &Warehouse::columnCount)
            .def_readonly("shelving_row_count", &Warehouse::shelvingRowCount)
            .def_readonly("shelving_width", &Warehouse::shelvingWidth)
            .def_readonly("shelving_height", &Warehouse::shelvingHeight)
            .def_readonly("shelving_padding", &Warehouse::shelvingPadding)
            .def_property_readonly("location_ids",
                                   [](const Warehouse& w) {
                                       return w.isGrid() ? std::vector<std::string>()
                                                         : w.locations->ids;
                                   })
            .def(
                    "location",
                    [](const Warehouse& w, const std::string& id) {
                        if (w.isGrid())
                            throw py::value_error(
                                    "a grid warehouse has no named locations: use "
                                    "WarehouseLocation(column, shelving_row, side, row)");
                        const auto found = w.locations->indexOf.find(id);
                        if (found == w.locations->indexOf.end())
                            throw py::value_error("unknown location '" + id + "'");
                        return WarehouseLocation::named(found->second, &w);
                    },
                    py::arg("id"), "The named location with this id.")
            .def(
                    "location_id",
                    [](const Warehouse& w, const WarehouseLocation& location) {
                        if (!w.isGrid() && !w.locations->holds(location.node))
                            throw py::value_error("not a location of this warehouse");
                        return locationLabel(w, location);
                    },
                    py::arg("location"),
                    "What the location is called: the id of a named location, the shelving id "
                    "of a grid one.")
            .def("__repr__", [](const Warehouse& w) {
                if (!w.isGrid())
                    return "<Warehouse of " + std::to_string(w.locations->size) +
                           " named locations>";
                return "<Warehouse grid " + std::to_string(w.columnCount) + " columns x " +
                       std::to_string(w.shelvingRowCount) + " shelving rows, shelvings " +
                       std::to_string(w.shelvingWidth) + " x " + std::to_string(w.shelvingHeight) +
                       " m, padding " + std::to_string(w.shelvingPadding) + " m>";
            });

    py::class_<Order>(m, "Order", py::module_local())
            .def(py::init([](std::string id) { return Order{std::move(id)}; }), py::arg("id"))
            .def_readwrite("id", &Order::id);

    py::class_<PickTask>(m, "PickTask", py::module_local())
            .def(py::init([](std::string id, int orderIndex, int volume,
                             const WarehouseLocation& location, std::string productName) {
                     if (volume <= 0) throw py::value_error("volume must be positive");
                     PickTask task;
                     task.id = std::move(id);
                     task.orderIndex = orderIndex;
                     task.productName = std::move(productName);
                     task.volume = volume;
                     task.location = location;
                     return task;
                 }),
                 py::arg("id"), py::arg("order_index"), py::arg("volume"), py::arg("location"),
                 py::arg("product_name") = std::string())
            .def_readwrite("id", &PickTask::id)
            .def_readwrite("order_index", &PickTask::orderIndex)
            .def_readwrite("product_name", &PickTask::productName)
            .def_readwrite("volume", &PickTask::volume)
            .def_readwrite("location", &PickTask::location)
            // Derived fields (indices, -1 == none), refreshed by
            // calculate_score / update_shadow_variables / solve.
            .def_readonly("trolley_index", &PickTask::trolleyIndex)
            .def_readonly("previous_pick_task", &PickTask::previousPickTask)
            .def_readonly("next_pick_task", &PickTask::nextPickTask)
            .def("is_last", &PickTask::isLast);

    py::class_<Trolley>(m, "Trolley", py::module_local())
            .def(py::init([](std::string id, int bucketCount, int bucketCapacity,
                             const WarehouseLocation& location) {
                     if (bucketCount < 0)
                         throw py::value_error("bucket_count must be non-negative");
                     if (bucketCapacity <= 0)
                         throw py::value_error("bucket_capacity must be positive");
                     Trolley trolley;
                     trolley.id = std::move(id);
                     trolley.bucketCount = bucketCount;
                     trolley.bucketCapacity = bucketCapacity;
                     trolley.location = location;
                     return trolley;
                 }),
                 py::arg("id"), py::arg("bucket_count"), py::arg("bucket_capacity"),
                 py::arg("location"))
            .def_readwrite("id", &Trolley::id)
            .def_readwrite("bucket_count", &Trolley::bucketCount)
            .def_readwrite("bucket_capacity", &Trolley::bucketCapacity)
            .def_readwrite("location", &Trolley::location)
            // The decision: the ordered pick-task indices.
            .def_readwrite("pick_task_indices", &Trolley::pickTaskIndices);

    py::class_<OrderPickingSolution>(m, "OrderPickingSolution", py::module_local())
            .def(py::init([](std::vector<Order> orders, std::vector<Trolley> trolleys,
                             std::vector<PickTask> pickTasks, const Warehouse* warehouse) {
                     for (const PickTask& task : pickTasks) {
                         if (task.orderIndex < 0 ||
                             task.orderIndex >= static_cast<int>(orders.size()))
                             throw py::value_error("pick task '" + task.id +
                                                   "' has an out-of-range order_index");
                     }
                     OrderPickingSolution solution;
                     if (warehouse != nullptr) solution.warehouse = *warehouse;
                     solution.orders = std::move(orders);
                     solution.trolleys = std::move(trolleys);
                     solution.pickTasks = std::move(pickTasks);
                     // Every location inside the warehouse (std::invalid_argument:
                     // ValueError).
                     checkLayout(solution);
                     return solution;
                 }),
                 py::arg("orders"), py::arg("trolleys"), py::arg("pick_tasks"),
                 py::arg("warehouse") = static_cast<const Warehouse*>(nullptr))
            // The layout: the default grid unless one was given.
            .def_readonly("warehouse", &OrderPickingSolution::warehouse)
            .def_readonly("orders", &OrderPickingSolution::orders)
            .def_readwrite("trolleys", &OrderPickingSolution::trolleys)
            .def_readonly("pick_tasks", &OrderPickingSolution::pickTasks)
            .def_readonly("score", &OrderPickingSolution::score)
            // Convenience: routes as {trolley id: [pick task ids]}.
            .def("routes", [](const OrderPickingSolution& solution) {
                py::dict out;
                for (const Trolley& trolley : solution.trolleys) {
                    py::list route;
                    for (int pickIndex : trolley.pickTaskIndices)
                        route.append(solution.pickTasks[pickIndex].id);
                    out[py::str(trolley.id)] = route;
                }
                return out;
            });

    m.def(
            "calculate_distance",
            [](const WarehouseLocation& start, const WarehouseLocation& end,
               const Warehouse* warehouse) {
                const Warehouse layout = warehouse != nullptr ? *warehouse : Warehouse{};
                if (layout.isGrid() && (start.node >= 0 || end.node >= 0))
                    throw py::value_error("a named location needs its warehouse");
                // Both inside the layout (std::invalid_argument: ValueError).
                checkLocation(layout, start, "start");
                checkLocation(layout, end, "end");
                return calculateDistance(layout, start, end);
            },
            py::arg("start"), py::arg("end"),
            py::arg("warehouse") = static_cast<const Warehouse*>(nullptr),
            "Distance in meters between two locations of the warehouse (the default grid "
            "when none is given).");

    m.def(
            "distance_to_travel",
            [](const OrderPickingSolution& solution, int trolleyIndex) {
                if (trolleyIndex < 0 || trolleyIndex >= static_cast<int>(solution.trolleys.size()))
                    throw py::value_error("trolley_index out of range");
                checkLayout(solution);
                return calculateDistanceToTravel(solution, solution.trolleys[trolleyIndex]);
            },
            py::arg("solution"), py::arg("trolley_index"),
            "Round-trip distance of one trolley's current pick list.");

    m.def(
            "update_shadow_variables",
            [](OrderPickingSolution& solution) {
                ScoreCalculator::updateShadowVariables(solution);
            },
            py::arg("solution"),
            "Re-derive every pick task's trolley_index / previous_pick_task / "
            "next_pick_task from the trolleys' pick lists.");

    m.def(
            "calculate_score",
            [](OrderPickingSolution& solution) {
                // A location may have been replaced since the solution was made.
                checkLayout(solution);
                return ScoreCalculator::score(solution);
            },
            py::arg("solution"),
            "Refresh the derived fields and recompute the hard / soft score "
            "(also stores solution.score).");

    // constraint_costs() is the only per-constraint surface.

    m.def("generate_demo_data", &buildDemoData, py::arg("trolleys_count") = 5,
          py::arg("bucket_count") = 4, py::arg("bucket_capacity") = 60 * 40 * 20,
          py::arg("orders_count") = 8, py::arg("random_seed") = 37,
          "The demo warehouse (deterministic for a given random_seed).");
    m.attr("build_demo_data") = m.attr("generate_demo_data");  // the name before 0.5.1

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("relocate_move_weight", &Solver::Config::relocate_weight)
            .def_readwrite("list_swap_move_weight", &Solver::Config::list_swap_weight)
            .def_readwrite("two_opt_move_weight", &Solver::Config::two_opt_weight)
            .def_readwrite("or_opt_move_weight", &Solver::Config::or_opt_weight)
            .def_readwrite("tail_swap_move_weight", &Solver::Config::tail_swap_weight)
            .def_readwrite("distance_nearby", &Solver::Config::distance_nearby)
            .def_readwrite("distance_nearby_probability",
                           &Solver::Config::distance_nearby_probability)
            .def_readwrite("distance_nearby_size", &Solver::Config::distance_nearby_size)
            .def_readwrite("order_consolidate_moves", &Solver::Config::order_consolidate_moves);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: mutates trolleys[*].pick_task_indices, refreshes
            // the derived fields and stores the best score found in
            // solution.score. The GIL is released so on_new_best can be fired
            // from the engine's worker threads.
            .def("solve", py::overload_cast<OrderPickingSolution&>(&Solver::solve),
                 py::arg("solution"), py::call_guard<py::gil_scoped_release>())
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.order_picking.constraints). The picks replace the defaults; None
            // keeps them. A name may be picked several times: every pick is its
            // own instance (a fresh copy of the default component) with its own
            // knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, OrderPickingSolution& solution,
                       const py::object& constraints) {
                        DecomposedCalculator calculator;
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                                .into(calculator);
                        py::gil_scoped_release release;
                        solver.solve(solution, calculator);
                    },
                    py::arg("solution"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly. The units of constraint_costs() are the trolleys.
    // Like calculate_score, it checks the locations first.
    opy::bind_constraints<OrderPickingSolution>(
            m, "solution", [] { return defaultConstraints(); },
            [](OrderPickingSolution& solution) { checkLayout(solution); });

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs().
    opy::PlacementNames<OrderPickingSolution> names;
    names.noun = "pick task";
    names.element = [](const OrderPickingSolution& s, int i) {
        return py::cast(s.pickTasks[static_cast<std::size_t>(i)].id);
    };
    names.list = [](const OrderPickingSolution& s, int l) {
        return py::cast(s.trolleys[static_cast<std::size_t>(l)].id);
    };
    opy::bind_placement_analysis<OrderPickingSolution, Score>(
            m, "solution",
            opy::placement_objective<OrderPickingSolution>(
                    [] { return defaultConstraints(); },
                    [](OrderPickingSolution& solution) { checkLayout(solution); }),
            names);
}
