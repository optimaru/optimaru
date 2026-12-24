// pybind11 bindings for the food-packaging C++ domain wrappers. The Python
// extension links the existing fp::* implementations and imports the generic
// optimaru engine from core/optimaru; the engine itself is not
// modified here.
//
// Times cross the boundary as int64 MINUTES from a common reference (the
// demo instance uses its Monday 00:00 as minute 0; the pydantic mirrors in
// food_packaging/models.py use epoch minutes and convert to/from
// datetime.datetime). The derived times are exposed as Optional[int]
// (None <-> fp::kNoTime, "no time").
#include <pybind11/functional.h>  // std::function <-> Python callable
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string / std::optional

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fp/constraints.hpp"
#include "fp/model/demo_data.hpp"
#include "fp/model/domain.hpp"
#include "fp/score/calculation/score_calculator.hpp"
#include "fp/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace fp;
namespace opy = optimaru::python;

namespace {

std::optional<std::int64_t> timeToPy(Minutes minute) {
    if (minute == kNoTime) return std::nullopt;
    return minute;
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Food packaging — optimaru engine-backed C++ wrapper exposed "
            "to Python";

    opy::bind_score<Score>(m)
            .def(py::init([](std::int64_t hard, std::int64_t medium, std::int64_t soft) {
                     return Score{hard, medium, soft};
                 }),
                 py::arg("hard") = 0, py::arg("medium") = 0, py::arg("soft") = 0)
            .def("__eq__", [](const Score& a, const Score& b) { return a == b; });

    py::class_<Product>(m, "Product", py::module_local())
            .def(py::init([](std::string id, std::string name) {
                     Product p;
                     p.id = std::move(id);
                     p.name = std::move(name);
                     return p;
                 }),
                 py::arg("id"), py::arg("name"))
            .def_readwrite("id", &Product::id)
            .def_readwrite("name", &Product::name);

    py::class_<Operator>(m, "Operator", py::module_local())
            .def(py::init([](std::string id) { return Operator{std::move(id)}; }), py::arg("id"))
            .def_readwrite("id", &Operator::id);

    py::class_<Job> job(m, "Job", py::module_local());
    job.def(py::init([](std::string id, std::string name, int productIndex,
                        std::int64_t durationMinutes, std::int64_t minStartMinute,
                        std::int64_t idealEndMinute, std::int64_t maxEndMinute, int priority,
                        bool pinned) {
                Job j;
                j.id = std::move(id);
                j.name = std::move(name);
                j.productIndex = productIndex;
                j.durationMinutes = durationMinutes;
                j.minStartTime = minStartMinute;
                j.idealEndTime = idealEndMinute;
                j.maxEndTime = maxEndMinute;
                j.priority = priority;
                j.pinned = pinned;
                return j;
            }),
            py::arg("id"), py::arg("name"), py::arg("product_index"), py::arg("duration_minutes"),
            py::arg("min_start_minute"), py::arg("ideal_end_minute"), py::arg("max_end_minute"),
            py::arg("priority") = 1, py::arg("pinned") = false)
            .def_readwrite("id", &Job::id)
            .def_readwrite("name", &Job::name)
            .def_readwrite("product_index", &Job::productIndex)
            .def_readwrite("duration_minutes", &Job::durationMinutes)
            // Data only: no constraint reads min_start_minute or priority.
            .def_readwrite("min_start_minute", &Job::minStartTime)
            .def_readwrite("ideal_end_minute", &Job::idealEndTime)
            .def_readwrite("max_end_minute", &Job::maxEndTime)
            .def_readwrite("priority", &Job::priority)
            .def_readwrite("pinned", &Job::pinned)
            // Derived fields (results; refreshed by update_shadow_variables /
            // calculate_score / Solver.solve).
            .def_readonly("line_index", &Job::lineIndex)
            .def_property_readonly("start_cleaning_minute",
                                   [](const Job& j) { return timeToPy(j.startCleaningDateTime); })
            .def_property_readonly("start_production_minute",
                                   [](const Job& j) { return timeToPy(j.startProductionDateTime); })
            .def_property_readonly("end_minute",
                                   [](const Job& j) { return timeToPy(j.endDateTime); });

    py::class_<Line>(m, "Line", py::module_local())
            .def(py::init([](std::string id, std::string name, std::int64_t startMinute,
                             int operator_index, std::vector<int> jobs) {
                     Line l;
                     l.id = std::move(id);
                     l.name = std::move(name);
                     l.startDateTime = startMinute;
                     l.operator_index = operator_index;
                     l.jobs = std::move(jobs);
                     return l;
                 }),
                 py::arg("id"), py::arg("name"), py::arg("start_minute"),
                 py::arg("operator_index") = -1, py::arg("jobs") = std::vector<int>{})
            .def_readwrite("id", &Line::id)
            .def_readwrite("name", &Line::name)
            .def_readwrite("start_minute", &Line::startDateTime)
            .def_readwrite("operator_index", &Line::operator_index)
            // The decision variable: ordered job indices.
            .def_readwrite("jobs", &Line::jobs);

    py::class_<PackagingSchedule>(m, "PackagingSchedule", py::module_local())
            .def(py::init([](std::int64_t fromMinute, std::int64_t toMinute,
                             std::vector<Product> products, std::vector<Minutes> cleanupMinutes,
                             std::vector<Operator> operators, std::vector<Line> lines,
                             std::vector<Job> jobs, std::vector<int> unassignedJobs) {
                     PackagingSchedule s;
                     s.fromMinute = fromMinute;
                     s.toMinute = toMinute;
                     s.products = std::move(products);
                     s.cleanupMinutes = std::move(cleanupMinutes);
                     s.operators = std::move(operators);
                     s.lines = std::move(lines);
                     s.jobs = std::move(jobs);
                     s.unassignedJobs = std::move(unassignedJobs);
                     return s;
                 }),
                 py::arg("from_minute"), py::arg("to_minute"), py::arg("products"),
                 py::arg("cleanup_minutes"), py::arg("operators"), py::arg("lines"),
                 py::arg("jobs"), py::arg("unassigned_jobs") = std::vector<int>{})
            .def_readwrite("from_minute", &PackagingSchedule::fromMinute)
            .def_readwrite("to_minute", &PackagingSchedule::toMinute)
            .def_readwrite("products", &PackagingSchedule::products)
            // Flat products x products matrix indexed [previous * count +
            // current]; -1 == missing entry (the pair may never be neighbours: scoring
            // such neighbours raises, and a solve that could produce them is refused).
            .def_readwrite("cleanup_minutes", &PackagingSchedule::cleanupMinutes)
            .def_readwrite("operators", &PackagingSchedule::operators)
            .def_readwrite("lines", &PackagingSchedule::lines)
            .def_readwrite("jobs", &PackagingSchedule::jobs)
            // The unassigned pool (jobs deliberately left on no line). Jobs in
            // no list at all are placed by the construction heuristic.
            .def_readwrite("unassigned_jobs", &PackagingSchedule::unassignedJobs)
            .def_readonly("score", &PackagingSchedule::score)
            .def("line_count", &PackagingSchedule::lineCount)
            .def(
                    "cleanup_of",
                    [](const PackagingSchedule& s, int previousProduct, int product) {
                        return s.cleanup(previousProduct, product);
                    },
                    py::arg("previous_product"), py::arg("product"),
                    "Cleanup minutes when `product` follows `previous_product`; -1 "
                    "== missing entry.")
            .def(
                    "update_shadow_variables",
                    [](PackagingSchedule& s) {
                        ScoreCalculator::refresh(s);  // validates the lists it walks
                        ScoreCalculator::updateShadowVariables(s);
                    },
                    "Recompute every job's derived fields (line_index, "
                    "start_cleaning/start_production/end) from the current lists.");

    // Every Python entry point that scores or solves prepares the schedule again
    // (ScoreCalculator::refresh): jobs, pins, lines, products and the cleanup matrix
    // are writable fields, and the C++ `prepared` flag cannot see them change.
    m.def(
            "calculate_score",
            [](PackagingSchedule& schedule) {
                ScoreCalculator::refresh(schedule);
                return ScoreCalculator::score(schedule);
            },
            py::arg("schedule"),
            "Full recompute of the hard/medium/soft score (also refreshes the "
            "derived job fields and stores schedule.score).");

    m.def("assign_missing_operators", &assignMissingOperators, py::arg("schedule"),
          "Give every operator-less line the least-used operator (the "
          "construction step for Line.operator_index).");

    m.def(
            "improve_operator_assignment",
            [](PackagingSchedule& schedule) {
                ScoreCalculator::refresh(schedule);  // validates the lists it walks
                return improveOperatorAssignment(schedule);
            },
            py::arg("schedule"),
            "Hill-climb the line->operator assignment with the job lists "
            "fixed; returns whether anything changed.");

    m.def("generate_demo_data", &generateDemoData, py::arg("line_count") = 5,
          py::arg("job_count") = 100,
          "The demo plant (deterministic, seed 37); minute 0 is the demo's "
          "Monday 00:00.");

    py::class_<Solver::Config> config(m, "SolverConfig", py::module_local());

    optimaru::python::bind_solver_config(config);
    config.def(py::init<>())
            // 0 = auto: 1, and 5 where a given plan has lines that share operators.
            .def_readwrite("operator_rounds", &Solver::Config::operator_rounds)
            .def_readwrite("relocate_move_weight", &Solver::Config::relocate_weight)
            .def_readwrite("list_swap_move_weight", &Solver::Config::list_swap_weight)
            .def_readwrite("two_opt_move_weight", &Solver::Config::two_opt_weight)
            .def_readwrite("or_opt_move_weight", &Solver::Config::or_opt_weight)
            .def_readwrite("tail_swap_move_weight", &Solver::Config::tail_swap_weight)
            // Nearby selection over the cleanup matrix (cheap-changeover
            // neighborhoods); probability 0 disables.
            .def_readwrite("nearby_probability", &Solver::Config::nearby_probability)
            .def_readwrite("nearby_size", &Solver::Config::nearby_size)
            // Early termination once bestScore >= (hard, medium*1e10 + soft) as
            // the ENGINE score; (0, -inf) stops at the first hard-feasible
            // solution.
            .def_property(
                    "best_score_limit",
                    [](const Solver::Config& c) {
                        return py::make_tuple(c.target_score.hard, c.target_score.soft);
                    },
                    [](Solver::Config& c, std::pair<std::int64_t, double> hs) {
                        c.target_score = optimaru::Score{hs.first, hs.second};
                    })
            // Callback fired on every new best solution: on_new_best(step,
            // score) with the hard/medium/soft score in the same levels as the
            // final schedule.score (solve_with_constraints reads them off the
            // calculator before the medium fold). The pybind11 wrapper
            // re-acquires the GIL, so it is safe from the engine's multi-start
            // worker threads too.
            .def_readwrite("on_new_best", &Solver::Config::on_new_best);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: mutates lines[*].jobs / unassigned_jobs (and
            // lines[*].operator_index where lines share operators), then
            // refreshes the derived job fields and schedule.score. The GIL is released so
            // parallel multi-start workers can fire on_new_best.
            .def("solve", py::overload_cast<PackagingSchedule&>(&Solver::solve),
                 py::arg("schedule"), py::call_guard<py::gil_scoped_release>())
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.food_packaging.constraints). The picks replace the defaults; None
            // keeps them. A name may be picked several times: every pick is its
            // own instance (a fresh copy of the default component) with its own
            // knobs. schedule.score then reports the three levels the assembly
            // put the terms on (a medium constraint with level='soft' lands on
            // soft).
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, PackagingSchedule& schedule, const py::object& constraints) {
                        ScoreCalculator::refresh(schedule);
                        // Not opy::solve_with_constraints, whose starts are independent:
                        // these meet after every leg (Config::parallel_solver_count).
                        const auto calculators = opy::calculators_for(
                                solver.config().parallel_solver_count, constraints,
                                [](const py::object& picks) {
                                    return opy::calculator_on<PackagingSchedule>(
                                            [] { return defaultConstraints(); }, picks);
                                });
                        py::gil_scoped_release release;
                        solver.solve(schedule, calculators);
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly. The units of constraint_costs() are the lists (the
    // packaging lines in order, then the unassigned pool); a per-line constraint
    // lists the lines it evaluates as "units" (never the pool).
    opy::bind_constraints<PackagingSchedule>(
            m, "schedule", [] { return defaultConstraints(); }, &ScoreCalculator::refresh);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs(). A job is placed alone at a position after a line's pinned jobs; the
    // unassigned jobs are the pool.
    opy::PlacementNames<PackagingSchedule> names;
    names.noun = "job";
    names.element = [](const PackagingSchedule& s, int i) {
        return py::cast(
                s.jobs[static_cast<std::size_t>(s.engineToJob[static_cast<std::size_t>(i)])].id);
    };
    names.list = [](const PackagingSchedule& s, int l) {
        return py::cast(s.lines[static_cast<std::size_t>(l)].id);
    };
    names.pool = [](const PackagingSchedule& s) { return s.lineCount(); };
    opy::bind_placement_analysis<PackagingSchedule, Score>(
            m, "schedule",
            opy::placement_objective<PackagingSchedule>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &ScoreCalculator::refresh),
            names);
}
