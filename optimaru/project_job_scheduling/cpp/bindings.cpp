#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string

#include <chrono>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "pjs/constraints.hpp"
#include "pjs/model/domain.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "pjs/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"
#include "optimaru/utils/value_range.hpp"

// A build's own constraints (optimaru::python::ConstraintExtension). This repository has none.
#if __has_include("pjs/ext/constraints.hpp")
#include "pjs/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace pjs;
namespace opy = optimaru::python;

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Project job scheduling (multi-project RCPSP with execution "
            "modes) — optimaru engine-backed C++ wrapper exposed to Python";

    opy::bind_score<Score>(m);

    py::enum_<JobType>(m, "JobType", py::module_local())
            .value("SOURCE", JobType::SOURCE)
            .value("STANDARD", JobType::STANDARD)
            .value("SINK", JobType::SINK);

    py::class_<Project>(m, "Project", py::module_local())
            .def(py::init([](std::string id, int releaseDate, int criticalPathDuration) {
                     Project p;
                     p.id = std::move(id);
                     p.releaseDate = releaseDate;
                     p.criticalPathDuration = criticalPathDuration;
                     return p;
                 }),
                 py::arg("id"), py::arg("release_date") = 0, py::arg("critical_path_duration") = 0)
            .def_readwrite("id", &Project::id)
            .def_readwrite("release_date", &Project::releaseDate)
            .def_readwrite("critical_path_duration", &Project::criticalPathDuration)
            .def("critical_path_end_date", &Project::criticalPathEndDate);

    py::class_<Resource>(m, "Resource", py::module_local())
            .def(py::init([](std::string id, int capacity, bool renewable, int project) {
                     Resource r;
                     r.id = std::move(id);
                     r.capacity = capacity;
                     r.renewable = renewable;
                     r.project = project;
                     return r;
                 }),
                 py::arg("id"), py::arg("capacity"), py::arg("renewable") = true,
                 py::arg("project") = -1)
            .def_readwrite("id", &Resource::id)
            .def_readwrite("capacity", &Resource::capacity)
            .def_readwrite("renewable", &Resource::renewable)
            .def_readwrite("project", &Resource::project);

    py::class_<ResourceRequirement>(m, "ResourceRequirement", py::module_local())
            .def(py::init([](int resource, int requirement) {
                     ResourceRequirement r;
                     r.resource = resource;
                     r.requirement = requirement;
                     return r;
                 }),
                 py::arg("resource"), py::arg("requirement"))
            .def_readwrite("resource", &ResourceRequirement::resource)
            .def_readwrite("requirement", &ResourceRequirement::requirement);

    py::class_<ExecutionMode>(m, "ExecutionMode", py::module_local())
            .def(py::init([](std::string id, int duration,
                             std::vector<ResourceRequirement> resourceRequirements) {
                     ExecutionMode e;
                     e.id = std::move(id);
                     e.duration = duration;
                     e.resourceRequirements = std::move(resourceRequirements);
                     return e;
                 }),
                 py::arg("id"), py::arg("duration") = 0,
                 py::arg("resource_requirements") = std::vector<ResourceRequirement>{})
            .def_readwrite("id", &ExecutionMode::id)
            .def_readwrite("duration", &ExecutionMode::duration)
            .def_readwrite("resource_requirements", &ExecutionMode::resourceRequirements);

    py::class_<Job>(m, "Job", py::module_local())
            .def(py::init([](std::string id, int project, JobType jobType,
                             std::vector<ExecutionMode> executionModes) {
                     Job j;
                     j.id = std::move(id);
                     j.project = project;
                     j.jobType = jobType;
                     j.executionModes = std::move(executionModes);
                     return j;
                 }),
                 py::arg("id"), py::arg("project"), py::arg("job_type") = JobType::STANDARD,
                 py::arg("execution_modes") = std::vector<ExecutionMode>{})
            .def_readwrite("id", &Job::id)
            .def_readwrite("project", &Job::project)
            .def_readwrite("job_type", &Job::jobType)
            .def_readwrite("execution_modes", &Job::executionModes);

    py::class_<Allocation>(m, "Allocation", py::module_local())
            .def(py::init([](std::string id, int job, std::vector<int> predecessorAllocations,
                             int modeDelay, bool pinned) {
                     Allocation a;
                     a.id = std::move(id);
                     a.job = job;
                     a.predecessorAllocations = std::move(predecessorAllocations);
                     a.modeDelay = modeDelay;
                     a.pinned = pinned;
                     return a;
                 }),
                 py::arg("id"), py::arg("job"),
                 py::arg("predecessor_allocations") = std::vector<int>{},
                 py::arg("mode_delay") = -1, py::arg("pinned") = false)
            .def_readwrite("id", &Allocation::id)
            .def_readwrite("job", &Allocation::job)
            .def_readwrite("predecessor_allocations", &Allocation::predecessorAllocations)
            .def_readwrite("mode_delay", &Allocation::modeDelay)
            .def_readwrite("pinned", &Allocation::pinned)
            .def_readonly("predecessors_done_date", &Allocation::predecessorsDoneDate)
            .def_readonly("start_date", &Allocation::startDate)
            .def_readonly("end_date", &Allocation::endDate);

    py::class_<ProjectJobSchedule>(m, "ProjectJobSchedule", py::module_local())
            .def(py::init([](std::vector<Project> projects, std::vector<Resource> resources,
                             std::vector<Job> jobs, std::vector<Allocation> allocations,
                             int delayRangeSize) {
                     ProjectJobSchedule schedule;
                     schedule.projects = std::move(projects);
                     schedule.resources = std::move(resources);
                     schedule.jobs = std::move(jobs);
                     schedule.allocations = std::move(allocations);
                     schedule.delayRangeSize = delayRangeSize;
                     // Throws ValueError on a bad instance.
                     ScoreCalculator::prepare(schedule);
                     return schedule;
                 }),
                 py::arg("projects"), py::arg("resources"), py::arg("jobs"), py::arg("allocations"),
                 py::arg("delay_range_size") = 500)
            .def_readonly("projects", &ProjectJobSchedule::projects)
            .def_readonly("resources", &ProjectJobSchedule::resources)
            .def_readonly("jobs", &ProjectJobSchedule::jobs)
            .def_readonly("allocations", &ProjectJobSchedule::allocations)
            .def_readonly("delay_range_size", &ProjectJobSchedule::delayRangeSize)
            .def_readonly("score", &ProjectJobSchedule::score)
            .def("allocation_count", &ProjectJobSchedule::allocationCount)
            .def_readonly("max_mode_count", &ProjectJobSchedule::maxModeCount)
            .def("value_count", &ProjectJobSchedule::value_count)
            .def(
                    "encode_value",
                    [](const ProjectJobSchedule& s, int delay, int modeSlot) {
                        if (delay < 0 || delay >= s.delayRangeSize)
                            throw py::value_error("delay out of range");
                        if (modeSlot < 0 || modeSlot >= s.maxModeCount)
                            throw py::value_error("mode_slot out of range");
                        return s.valueOf(delay, modeSlot);
                    },
                    py::arg("delay"), py::arg("mode_slot"),
                    "delay * max_mode_count + mode_slot; a mode INDEX of the job is "
                    "always a valid slot.")
            .def("delay_of_value", &ProjectJobSchedule::delayOfValue, py::arg("value"))
            .def("mode_slot_of_value", &ProjectJobSchedule::modeSlotOfValue, py::arg("value"))
            .def("execution_mode_index_of_value", &ProjectJobSchedule::executionModeIndexOfValue,
                 py::arg("allocation"), py::arg("value"),
                 "The decoded execution mode index (slot modulo the job's own "
                 "mode count).")
            .def("assignment",
                 [](const ProjectJobSchedule& schedule) {
                     std::vector<int> assignment;
                     assignment.reserve(schedule.allocations.size());
                     for (const Allocation& allocation : schedule.allocations)
                         assignment.push_back(allocation.modeDelay);
                     return assignment;
                 })
            .def(
                    "set_assignment",
                    [](ProjectJobSchedule& schedule, const std::vector<int>& assignment) {
                        if (assignment.size() != schedule.allocations.size())
                            throw py::value_error(
                                    "assignment length must equal the allocation count");
                        // prepare() ran in the constructor and does not run again.
                        for (std::size_t i = 0; i < assignment.size(); ++i)
                            optimaru::require_value_in_range(
                                    assignment[i], schedule.value_count(), "allocation",
                                    schedule.allocations[i].id, "mode_delay");
                        for (std::size_t i = 0; i < assignment.size(); ++i)
                            schedule.allocations[i].modeDelay = assignment[i];
                    },
                    py::arg("assignment"));

    m.def("calculate_score", &ScoreCalculator::score, py::arg("schedule"),
          "Full recompute of the hard / medium / soft score; also refreshes "
          "every allocation's derived dates and stores schedule.score.");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            .def_readwrite("serial_schedule_moves", &Solver::Config::serial_schedule_moves)
            .def_readwrite("custom_move_probability", &Solver::Config::custom_move_probability)
            // INT64_MIN on medium or soft means no floor (toEngineScoreLimit).
            .def_property(
                    "best_score_limit",
                    [](const Solver::Config& c) {
                        return py::make_tuple(c.target_score.hard, c.target_score.medium,
                                              c.target_score.soft);
                    },
                    [](Solver::Config& c,
                       std::tuple<std::int64_t, std::int64_t, std::int64_t> hms) {
                        c.target_score =
                                Score{std::get<0>(hms), std::get<1>(hms), std::get<2>(hms)};
                    });

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<ProjectJobSchedule&>(&Solver::solve),
                 py::arg("schedule"), py::call_guard<py::gil_scoped_release>())
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, ProjectJobSchedule& schedule,
                       const py::object& constraints) {
                        ScoreCalculator::prepare(schedule);
                        opy::solve_with_constraints(
                                solver, schedule, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());

    opy::bind_constraints<ProjectJobSchedule>(
            m, "schedule", [] { return defaultConstraints(); }, &ScoreCalculator::prepare);

    opy::PlacementNames<ProjectJobSchedule> names;
    names.noun = "allocation";
    names.element = [](const ProjectJobSchedule& s, int i) {
        return py::cast(s.allocations[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const ProjectJobSchedule& s, int e, int v) -> py::object {
        (void)e;
        return py::make_tuple(s.executionModeOf(e, v).id, s.delayOfValue(v));
    };
    // Mode slots past a job's own modes decode to one of them: rank each (mode, delay) once.
    names.canonical_value = [](const ProjectJobSchedule& s, int e, int v) {
        return s.valueOf(s.delayOfValue(v), s.executionModeIndexOfValue(e, v));
    };
    opy::bind_placement_analysis<ProjectJobSchedule, Score>(
            m, "schedule",
            opy::placement_objective<ProjectJobSchedule>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &ScoreCalculator::prepare),
            names);
}
