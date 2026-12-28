#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::map / std::optional / std::string

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "ba/constraints.hpp"
#include "ba/model/domain.hpp"
#include "ba/score/calculation/score_calculator.hpp"
#include "ba/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace ba;
namespace opy = optimaru::python;

namespace {

// Prepares again before every score or solve from Python, which may have changed the problem since
// the last one. O(problem size).
void fresh(BedPlan& plan) {
    plan.prepared = false;
    ScoreCalculator::prepare(plan);
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Bed allocation (hospital bed scheduling) — optimaru "
            "engine-backed C++ wrapper exposed to Python";

    opy::bind_score<Score>(m);

    py::enum_<Gender>(m, "Gender", py::module_local())
            .value("MALE", Gender::MALE)
            .value("FEMALE", Gender::FEMALE);

    py::enum_<GenderLimitation>(m, "GenderLimitation", py::module_local())
            .value("ANY_GENDER", GenderLimitation::ANY_GENDER)
            .value("MALE_ONLY", GenderLimitation::MALE_ONLY)
            .value("FEMALE_ONLY", GenderLimitation::FEMALE_ONLY)
            .value("SAME_GENDER", GenderLimitation::SAME_GENDER);

    py::class_<Department>(m, "Department", py::module_local())
            .def(py::init([](std::string id, std::string name,
                             std::map<std::string, int> specialtyToPriority,
                             std::optional<int> minimumAge, std::optional<int> maximumAge) {
                     Department d;
                     d.id = std::move(id);
                     d.name = std::move(name);
                     d.specialtyToPriority = std::move(specialtyToPriority);
                     d.minimumAge = minimumAge;
                     d.maximumAge = maximumAge;
                     return d;
                 }),
                 py::arg("id"), py::arg("name"),
                 py::arg("specialty_to_priority") = std::map<std::string, int>{},
                 py::arg("minimum_age") = std::nullopt, py::arg("maximum_age") = std::nullopt)
            .def_readwrite("id", &Department::id)
            .def_readwrite("name", &Department::name)
            .def_readwrite("specialty_to_priority", &Department::specialtyToPriority)
            .def_readwrite("minimum_age", &Department::minimumAge)
            .def_readwrite("maximum_age", &Department::maximumAge);

    py::class_<Room>(m, "Room", py::module_local())
            .def(py::init([](std::string id, std::string name, int department, int capacity,
                             GenderLimitation genderLimitation,
                             std::vector<std::string> equipment) {
                     Room r;
                     r.id = std::move(id);
                     r.name = std::move(name);
                     r.department = department;
                     r.capacity = capacity;
                     r.genderLimitation = genderLimitation;
                     r.equipment = std::move(equipment);
                     return r;
                 }),
                 py::arg("id"), py::arg("name"), py::arg("department") = 0, py::arg("capacity") = 1,
                 py::arg("gender_limitation") = GenderLimitation::ANY_GENDER,
                 py::arg("equipment") = std::vector<std::string>{})
            .def_readwrite("id", &Room::id)
            .def_readwrite("name", &Room::name)
            .def_readwrite("department", &Room::department)
            .def_readwrite("capacity", &Room::capacity)
            .def_readwrite("gender_limitation", &Room::genderLimitation)
            .def_readwrite("equipment", &Room::equipment);

    py::class_<Bed>(m, "Bed", py::module_local())
            .def(py::init([](std::string id, int room, int indexInRoom) {
                     Bed b;
                     b.id = std::move(id);
                     b.room = room;
                     b.indexInRoom = indexInRoom;
                     return b;
                 }),
                 py::arg("id"), py::arg("room"), py::arg("index_in_room") = 0)
            .def_readwrite("id", &Bed::id)
            .def_readwrite("room", &Bed::room)
            .def_readwrite("index_in_room", &Bed::indexInRoom);

    py::class_<Stay>(m, "Stay", py::module_local())
            .def(py::init([](std::string id, std::string patientName, Gender patientGender,
                             int patientAge, int arrivalDay, int departureDay,
                             std::string specialty,
                             std::optional<int> patientPreferredMaximumRoomCapacity,
                             std::vector<std::string> patientRequiredEquipment,
                             std::vector<std::string> patientPreferredEquipment, int bed) {
                     Stay s;
                     s.id = std::move(id);
                     s.patientName = std::move(patientName);
                     s.patientGender = patientGender;
                     s.patientAge = patientAge;
                     s.arrivalDay = arrivalDay;
                     s.departureDay = departureDay;
                     s.specialty = std::move(specialty);
                     s.patientPreferredMaximumRoomCapacity = patientPreferredMaximumRoomCapacity;
                     s.patientRequiredEquipment = std::move(patientRequiredEquipment);
                     s.patientPreferredEquipment = std::move(patientPreferredEquipment);
                     s.bed = bed;
                     return s;
                 }),
                 py::arg("id"), py::arg("patient_name"), py::arg("patient_gender"),
                 py::arg("patient_age"), py::arg("arrival_day"), py::arg("departure_day"),
                 py::arg("specialty") = "",
                 py::arg("patient_preferred_maximum_room_capacity") = std::nullopt,
                 py::arg("patient_required_equipment") = std::vector<std::string>{},
                 py::arg("patient_preferred_equipment") = std::vector<std::string>{},
                 py::arg("bed") = -1)
            .def_readwrite("id", &Stay::id)
            .def_readwrite("patient_name", &Stay::patientName)
            .def_readwrite("patient_gender", &Stay::patientGender)
            .def_readwrite("patient_age", &Stay::patientAge)
            .def_readwrite("patient_preferred_maximum_room_capacity",
                           &Stay::patientPreferredMaximumRoomCapacity)
            .def_readwrite("patient_required_equipment", &Stay::patientRequiredEquipment)
            .def_readwrite("patient_preferred_equipment", &Stay::patientPreferredEquipment)
            .def_readwrite("arrival_day", &Stay::arrivalDay)
            .def_readwrite("departure_day", &Stay::departureDay)
            .def_readwrite("specialty", &Stay::specialty)
            .def_readwrite("bed", &Stay::bed)
            .def("night_count", &Stay::nightCount)
            .def("same_night_count", &Stay::sameNightCount, py::arg("other"));

    py::class_<BedPlan>(m, "BedPlan", py::module_local())
            .def(py::init([](std::vector<Department> departments, std::vector<Room> rooms,
                             std::vector<Bed> beds, std::vector<Stay> stays) {
                     BedPlan plan;
                     plan.departments = std::move(departments);
                     plan.rooms = std::move(rooms);
                     plan.beds = std::move(beds);
                     plan.stays = std::move(stays);
                     return plan;
                 }),
                 py::arg("departments"), py::arg("rooms"), py::arg("beds"), py::arg("stays"))
            .def_readonly("departments", &BedPlan::departments)
            .def_readonly("rooms", &BedPlan::rooms)
            .def_readonly("beds", &BedPlan::beds)
            .def_readonly("stays", &BedPlan::stays)
            .def_readonly("score", &BedPlan::score)
            .def("bed_count", &BedPlan::bedCount)
            .def("no_bed_value", &BedPlan::noBedValue,
                 "The \"no bed\" sentinel value (== bed_count()); a stay on it "
                 "is unassigned, penalized per night on the medium "
                 "level (unassigned_stays_cost).")
            .def("assignment",
                 [](const BedPlan& plan) {
                     std::vector<int> assignment;
                     assignment.reserve(plan.stays.size());
                     for (const Stay& stay : plan.stays) assignment.push_back(stay.bed);
                     return assignment;
                 })
            .def(
                    "set_assignment",
                    [](BedPlan& plan, const std::vector<int>& assignment) {
                        if (assignment.size() != plan.stays.size())
                            throw py::value_error("assignment length must equal the stay count");
                        for (std::size_t i = 0; i < assignment.size(); ++i)
                            plan.stays[i].bed = assignment[i];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](BedPlan& plan) {
                fresh(plan);
                return ScoreCalculator::score(plan);
            },
            py::arg("plan"),
            "Full recompute of the hard / medium / soft score (also stores "
            "plan.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            .def_readwrite("nearby_probability", &Solver::Config::nearby_probability)
            .def_readwrite("kempe_chain_moves", &Solver::Config::kempe_chain_moves)
            .def_readwrite("nearby_size", &Solver::Config::nearby_size)
            // (hard, medium, soft); INT64_MIN on medium or soft = no floor there
            // (toEngineScoreLimit).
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
            .def(
                    "solve",
                    [](Solver& solver, BedPlan& plan) {
                        fresh(plan);
                        py::gil_scoped_release release;
                        solver.solve(plan);
                    },
                    py::arg("plan"))
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, BedPlan& plan, const py::object& constraints) {
                        fresh(plan);
                        opy::solve_with_constraints(
                                solver, plan, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("plan"), py::arg("constraints") = py::none());

    opy::bind_constraints<BedPlan>(m, "plan", [] { return defaultConstraints(); }, &fresh);

    // The values are the beds and "no bed" (None).
    opy::PlacementNames<BedPlan> names;
    names.noun = "stay";
    names.element = [](const BedPlan& s, int i) {
        return py::cast(s.stays[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const BedPlan& s, int e, int v) -> py::object {
        (void)e;
        return v == s.noBedValue() ? py::none() : py::cast(s.beds[static_cast<std::size_t>(v)].id);
    };
    // A stay on "no bed" is listed as unplaced.
    names.unplaced_value = [](const BedPlan& s, int e, int v) {
        (void)e;
        return v == s.noBedValue();
    };
    opy::bind_placement_analysis<BedPlan, Score>(m, "plan",
                                                 opy::placement_objective<BedPlan>(
                                                         [] {
                                                             {
                                                                 return defaultConstraints();
                                                             }
                                                         },
                                                         &fresh),
                                                 names);
}
