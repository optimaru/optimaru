// pybind11 bindings for the conference-scheduling C++ domain wrappers.
// The Python extension links the existing cs::* implementations and imports
// the generic optimaru engine from core/optimaru; the engine itself
// is not modified here.
#include <pybind11/functional.h>  // std::function <-> Python callable
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string conversions

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace cs;
namespace opy = optimaru::python;

namespace {

// prepare() runs once per object (its `prepared` flag), and Python may have changed
// the problem since the last score or solve: a list hands out its elements in place,
// and a field can be assigned. Every call from Python that scores or solves therefore
// prepares again, on the problem as it is now. O(problem size), once per call.
void fresh(ConferenceSchedule& schedule) {
    schedule.prepared = false;
    ScoreCalculator::prepare(schedule);
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Conference scheduling — optimaru engine-backed C++ wrapper "
            "exposed to Python";

    opy::bind_score<Score>(m);

    py::class_<Timeslot>(m, "Timeslot", py::module_local())
            .def(py::init([](std::string id, std::int64_t startMinute, std::int64_t endMinute,
                             std::vector<int> talkTypes, std::vector<std::string> tags) {
                     Timeslot t;
                     t.id = std::move(id);
                     t.startMinute = startMinute;
                     t.endMinute = endMinute;
                     t.talkTypes = std::move(talkTypes);
                     t.tags = std::move(tags);
                     return t;
                 }),
                 py::arg("id"), py::arg("start_minute"), py::arg("end_minute"),
                 py::arg("talk_types"), py::arg("tags") = std::vector<std::string>{})
            .def_readwrite("id", &Timeslot::id)
            .def_readwrite("start_minute", &Timeslot::startMinute)
            .def_readwrite("end_minute", &Timeslot::endMinute)
            .def_readwrite("talk_types", &Timeslot::talkTypes)
            .def_readwrite("tags", &Timeslot::tags)
            .def("duration_in_minutes", &Timeslot::durationInMinutes);

    py::class_<Room>(m, "Room", py::module_local())
            .def(py::init([](std::string id, std::string name, int capacity,
                             std::vector<int> talkTypes, std::vector<int> unavailableTimeslots,
                             std::vector<std::string> tags) {
                     Room r;
                     r.id = std::move(id);
                     r.name = std::move(name);
                     r.capacity = capacity;
                     r.talkTypes = std::move(talkTypes);
                     r.unavailableTimeslots = std::move(unavailableTimeslots);
                     r.tags = std::move(tags);
                     return r;
                 }),
                 py::arg("id"), py::arg("name") = std::string{}, py::arg("capacity") = 0,
                 py::arg("talk_types") = std::vector<int>{},
                 py::arg("unavailable_timeslots") = std::vector<int>{},
                 py::arg("tags") = std::vector<std::string>{})
            .def_readwrite("id", &Room::id)
            .def_readwrite("name", &Room::name)
            .def_readwrite("capacity", &Room::capacity)
            .def_readwrite("talk_types", &Room::talkTypes)
            .def_readwrite("unavailable_timeslots", &Room::unavailableTimeslots)
            .def_readwrite("tags", &Room::tags);

    py::class_<Speaker>(m, "Speaker", py::module_local())
            .def(py::init([](std::string id, std::string name,
                             std::vector<int> unavailableTimeslots,
                             std::vector<std::string> requiredTimeslotTags,
                             std::vector<std::string> preferredTimeslotTags,
                             std::vector<std::string> prohibitedTimeslotTags,
                             std::vector<std::string> undesiredTimeslotTags,
                             std::vector<std::string> requiredRoomTags,
                             std::vector<std::string> preferredRoomTags,
                             std::vector<std::string> prohibitedRoomTags,
                             std::vector<std::string> undesiredRoomTags) {
                     Speaker s;
                     s.id = std::move(id);
                     s.name = std::move(name);
                     s.unavailableTimeslots = std::move(unavailableTimeslots);
                     s.requiredTimeslotTags = std::move(requiredTimeslotTags);
                     s.preferredTimeslotTags = std::move(preferredTimeslotTags);
                     s.prohibitedTimeslotTags = std::move(prohibitedTimeslotTags);
                     s.undesiredTimeslotTags = std::move(undesiredTimeslotTags);
                     s.requiredRoomTags = std::move(requiredRoomTags);
                     s.preferredRoomTags = std::move(preferredRoomTags);
                     s.prohibitedRoomTags = std::move(prohibitedRoomTags);
                     s.undesiredRoomTags = std::move(undesiredRoomTags);
                     return s;
                 }),
                 py::arg("id"), py::arg("name") = std::string{},
                 py::arg("unavailable_timeslots") = std::vector<int>{},
                 py::arg("required_timeslot_tags") = std::vector<std::string>{},
                 py::arg("preferred_timeslot_tags") = std::vector<std::string>{},
                 py::arg("prohibited_timeslot_tags") = std::vector<std::string>{},
                 py::arg("undesired_timeslot_tags") = std::vector<std::string>{},
                 py::arg("required_room_tags") = std::vector<std::string>{},
                 py::arg("preferred_room_tags") = std::vector<std::string>{},
                 py::arg("prohibited_room_tags") = std::vector<std::string>{},
                 py::arg("undesired_room_tags") = std::vector<std::string>{})
            .def_readwrite("id", &Speaker::id)
            .def_readwrite("name", &Speaker::name)
            .def_readwrite("unavailable_timeslots", &Speaker::unavailableTimeslots)
            .def_readwrite("required_timeslot_tags", &Speaker::requiredTimeslotTags)
            .def_readwrite("preferred_timeslot_tags", &Speaker::preferredTimeslotTags)
            .def_readwrite("prohibited_timeslot_tags", &Speaker::prohibitedTimeslotTags)
            .def_readwrite("undesired_timeslot_tags", &Speaker::undesiredTimeslotTags)
            .def_readwrite("required_room_tags", &Speaker::requiredRoomTags)
            .def_readwrite("preferred_room_tags", &Speaker::preferredRoomTags)
            .def_readwrite("prohibited_room_tags", &Speaker::prohibitedRoomTags)
            .def_readwrite("undesired_room_tags", &Speaker::undesiredRoomTags);

    py::class_<Talk>(m, "Talk", py::module_local())
            .def(py::init([](std::string code, std::string title, int talkType,
                             std::vector<int> speakers, std::vector<std::string> themeTrackTags,
                             std::vector<std::string> sectorTags,
                             std::vector<std::string> audienceTypes, int audienceLevel,
                             std::vector<std::string> contentTags, std::string language,
                             int favoriteCount, int crowdControlRisk,
                             std::vector<int> prerequisiteTalks,
                             std::vector<std::string> mutuallyExclusiveTalksTags,
                             std::vector<std::string> requiredTimeslotTags,
                             std::vector<std::string> preferredTimeslotTags,
                             std::vector<std::string> prohibitedTimeslotTags,
                             std::vector<std::string> undesiredTimeslotTags,
                             std::vector<std::string> requiredRoomTags,
                             std::vector<std::string> preferredRoomTags,
                             std::vector<std::string> prohibitedRoomTags,
                             std::vector<std::string> undesiredRoomTags, int slotRoom,
                             bool pinned) {
                     Talk t;
                     t.code = std::move(code);
                     t.title = std::move(title);
                     t.talkType = talkType;
                     t.speakers = std::move(speakers);
                     t.themeTrackTags = std::move(themeTrackTags);
                     t.sectorTags = std::move(sectorTags);
                     t.audienceTypes = std::move(audienceTypes);
                     t.audienceLevel = audienceLevel;
                     t.contentTags = std::move(contentTags);
                     t.language = std::move(language);
                     t.favoriteCount = favoriteCount;
                     t.crowdControlRisk = crowdControlRisk;
                     t.prerequisiteTalks = std::move(prerequisiteTalks);
                     t.mutuallyExclusiveTalksTags = std::move(mutuallyExclusiveTalksTags);
                     t.requiredTimeslotTags = std::move(requiredTimeslotTags);
                     t.preferredTimeslotTags = std::move(preferredTimeslotTags);
                     t.prohibitedTimeslotTags = std::move(prohibitedTimeslotTags);
                     t.undesiredTimeslotTags = std::move(undesiredTimeslotTags);
                     t.requiredRoomTags = std::move(requiredRoomTags);
                     t.preferredRoomTags = std::move(preferredRoomTags);
                     t.prohibitedRoomTags = std::move(prohibitedRoomTags);
                     t.undesiredRoomTags = std::move(undesiredRoomTags);
                     t.slotRoom = slotRoom;
                     t.pinned = pinned;
                     return t;
                 }),
                 py::arg("code"), py::arg("title") = std::string{}, py::arg("talk_type") = 0,
                 py::arg("speakers") = std::vector<int>{},
                 py::arg("theme_track_tags") = std::vector<std::string>{},
                 py::arg("sector_tags") = std::vector<std::string>{},
                 py::arg("audience_types") = std::vector<std::string>{},
                 py::arg("audience_level") = 0,
                 py::arg("content_tags") = std::vector<std::string>{},
                 py::arg("language") = std::string{"en"}, py::arg("favorite_count") = 0,
                 py::arg("crowd_control_risk") = 0,
                 py::arg("prerequisite_talks") = std::vector<int>{},
                 py::arg("mutually_exclusive_talks_tags") = std::vector<std::string>{},
                 py::arg("required_timeslot_tags") = std::vector<std::string>{},
                 py::arg("preferred_timeslot_tags") = std::vector<std::string>{},
                 py::arg("prohibited_timeslot_tags") = std::vector<std::string>{},
                 py::arg("undesired_timeslot_tags") = std::vector<std::string>{},
                 py::arg("required_room_tags") = std::vector<std::string>{},
                 py::arg("preferred_room_tags") = std::vector<std::string>{},
                 py::arg("prohibited_room_tags") = std::vector<std::string>{},
                 py::arg("undesired_room_tags") = std::vector<std::string>{},
                 py::arg("slot_room") = -1, py::arg("pinned") = false)
            .def_readwrite("code", &Talk::code)
            .def_readwrite("title", &Talk::title)
            .def_readwrite("talk_type", &Talk::talkType)
            .def_readwrite("speakers", &Talk::speakers)
            .def_readwrite("theme_track_tags", &Talk::themeTrackTags)
            .def_readwrite("sector_tags", &Talk::sectorTags)
            .def_readwrite("audience_types", &Talk::audienceTypes)
            .def_readwrite("audience_level", &Talk::audienceLevel)
            .def_readwrite("content_tags", &Talk::contentTags)
            .def_readwrite("language", &Talk::language)
            .def_readwrite("required_timeslot_tags", &Talk::requiredTimeslotTags)
            .def_readwrite("preferred_timeslot_tags", &Talk::preferredTimeslotTags)
            .def_readwrite("prohibited_timeslot_tags", &Talk::prohibitedTimeslotTags)
            .def_readwrite("undesired_timeslot_tags", &Talk::undesiredTimeslotTags)
            .def_readwrite("required_room_tags", &Talk::requiredRoomTags)
            .def_readwrite("preferred_room_tags", &Talk::preferredRoomTags)
            .def_readwrite("prohibited_room_tags", &Talk::prohibitedRoomTags)
            .def_readwrite("undesired_room_tags", &Talk::undesiredRoomTags)
            .def_readwrite("mutually_exclusive_talks_tags", &Talk::mutuallyExclusiveTalksTags)
            .def_readwrite("prerequisite_talks", &Talk::prerequisiteTalks)
            .def_readwrite("favorite_count", &Talk::favoriteCount)
            .def_readwrite("crowd_control_risk", &Talk::crowdControlRisk)
            .def_readwrite("slot_room", &Talk::slotRoom)
            .def_readwrite("pinned", &Talk::pinned);

    py::class_<ConferenceSchedule>(m, "ConferenceSchedule", py::module_local())
            .def(py::init([](std::string name, std::vector<std::string> talkTypes,
                             std::vector<Timeslot> timeslots, std::vector<Room> rooms,
                             std::vector<Speaker> speakers, std::vector<Talk> talks,
                             int minimumConsecutiveTalksPauseInMinutes) {
                     ConferenceSchedule c;
                     c.name = std::move(name);
                     c.talkTypes = std::move(talkTypes);
                     c.timeslots = std::move(timeslots);
                     c.rooms = std::move(rooms);
                     c.speakers = std::move(speakers);
                     c.talks = std::move(talks);
                     c.minimumConsecutiveTalksPauseInMinutes =
                             minimumConsecutiveTalksPauseInMinutes;
                     return c;
                 }),
                 py::arg("name"), py::arg("talk_types"), py::arg("timeslots"), py::arg("rooms"),
                 py::arg("speakers"), py::arg("talks"),
                 py::arg("minimum_consecutive_talks_pause_in_minutes") = 30)
            .def_readwrite("name", &ConferenceSchedule::name)
            .def_readwrite("talk_types", &ConferenceSchedule::talkTypes)
            .def_readwrite("timeslots", &ConferenceSchedule::timeslots)
            .def_readwrite("rooms", &ConferenceSchedule::rooms)
            .def_readwrite("speakers", &ConferenceSchedule::speakers)
            // NOTE: element access returns copies; use set_assignment for bulk
            // slot_room writes.
            .def_readwrite("talks", &ConferenceSchedule::talks)
            .def_readwrite("minimum_consecutive_talks_pause_in_minutes",
                           &ConferenceSchedule::minimumConsecutiveTalksPauseInMinutes)
            .def_readonly("score", &ConferenceSchedule::score)
            .def_readonly("prepared", &ConferenceSchedule::prepared)
            // composite slotRoom encoding helpers (see cs/model/domain.hpp)
            .def("timeslot_count", &ConferenceSchedule::timeslotCount)
            .def("room_count", &ConferenceSchedule::roomCount)
            .def("talk_count", &ConferenceSchedule::talkCount)
            .def("slot_room_count", &ConferenceSchedule::slotRoomCount)
            .def("slot_room_of", &ConferenceSchedule::slotRoomOf, py::arg("timeslot_index"),
                 py::arg("room_index"))
            .def("timeslot_index_of", &ConferenceSchedule::timeslotIndexOf, py::arg("slot_room"))
            .def("room_index_of", &ConferenceSchedule::roomIndexOf, py::arg("slot_room"))
            // Convenience: the current slotRoom per talk (the solution).
            .def("assignment",
                 [](const ConferenceSchedule& c) {
                     std::vector<int> a;
                     a.reserve(c.talks.size());
                     for (const Talk& talk : c.talks) a.push_back(talk.slotRoom);
                     return a;
                 })
            // Bulk write of the decision variable (talk access via .talks
            // returns copies, so per-talk writes would be lost).
            .def(
                    "set_assignment",
                    [](ConferenceSchedule& c, const std::vector<int>& a) {
                        if (a.size() != c.talks.size())
                            throw py::value_error("assignment length must equal the talk count");
                        // prepare() checks the talks once; these values come after it.
                        for (int slotRoom : a) {
                            if (slotRoom < -1 || slotRoom >= c.slotRoomCount())
                                throw py::value_error("slot_room out of range");
                        }
                        for (std::size_t i = 0; i < a.size(); ++i) c.talks[i].slotRoom = a[i];
                    },
                    py::arg("assignment"));

    // No Python Breakdown class: constraint_costs() is the one
    // per-constraint surface. The C++
    // cs::Breakdown keeps its members, named after the registry names.

    m.def(
            "calculate_score",
            [](ConferenceSchedule& schedule) {
                fresh(schedule);
                return ScoreCalculator::score(schedule);
            },
            py::arg("schedule"), "Full recompute of the score (also stores schedule.score).");
    m.def("prepare", &fresh, py::arg("schedule"),
          "Normalize the instance in place (idempotent; also run by "
          "calculate_score / constraint_costs / Solver.solve).");

    py::class_<Solver::Config> config(m, "SolverConfig", py::module_local());

    optimaru::python::bind_solver_config(config);
    config.def(py::init<>())
            // Consecutive local-search runs sharing the one time limit; each
            // restarts from the previous run's best (see cs/solver.hpp).
            .def_property(
                    "restart_segments", [](const Solver::Config& c) { return c.restart_segments; },
                    [](Solver::Config& c, int segments) {
                        if (segments <= 0)
                            throw py::value_error("restart_segments must be positive");
                        c.restart_segments = segments;
                    })
            .def_readwrite("descent_weight", &Solver::Config::descent_weight)
            // Violation-guided entity selection probability (0 = off; see
            // cs/solver.hpp).
            .def_readwrite("hot_talk_probability", &Solver::Config::hot_talk_probability)
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            // Bias change moves toward the talk's type-compatible cells (see
            // cs/solver.hpp).
            .def_readwrite("compatible_value_probability",
                           &Solver::Config::compatible_value_probability);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: sets talk.slot_room and schedule.score. The GIL is
            // released so parallel multi-start workers can fire on_new_best.
            .def(
                    "solve",
                    [](Solver& solver, ConferenceSchedule& schedule) {
                        fresh(schedule);
                        py::gil_scoped_release release;
                        solver.solve(schedule);
                    },
                    py::arg("schedule"))
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.conference_scheduling.constraints). The picks replace the
            // defaults; None keeps them. A name may be picked several times:
            // every pick is its own instance (a fresh copy of the default
            // component) with its own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, ConferenceSchedule& schedule,
                       const py::object& constraints) {
                        fresh(schedule);
                        DecomposedCalculator calculator;
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                                .into(calculator);
                        py::gil_scoped_release release;
                        solver.solve(schedule, calculator);
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly. Every constraint is global, so constraint_costs() reports
    // one total each; the three *_diversity_cost rewards are <= 0.
    opy::bind_constraints<ConferenceSchedule>(
            m, "schedule", [] { return defaultConstraints(); }, &fresh);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs(). A value is a (timeslot id, room id) pair.
    opy::PlacementNames<ConferenceSchedule> names;
    names.noun = "talk";
    names.element = [](const ConferenceSchedule& s, int i) {
        return py::cast(s.talks[static_cast<std::size_t>(i)].code);
    };
    names.value = [](const ConferenceSchedule& s, int e, int v) -> py::object {
        (void)e;
        return py::make_tuple(s.timeslots[static_cast<std::size_t>(s.timeslotIndexOf(v))].id,
                              s.rooms[static_cast<std::size_t>(s.roomIndexOf(v))].id);
    };
    opy::bind_placement_analysis<ConferenceSchedule, Score>(
            m, "schedule",
            opy::placement_objective<ConferenceSchedule>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &fresh),
            names);
}
