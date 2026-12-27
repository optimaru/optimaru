// pybind11 bindings for the sports-league-scheduling C++ domain wrappers.
// The Python extension links the existing sls::* implementations and imports
// the generic optimaru engine from core/optimaru; the engine itself
// is not modified here.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string conversions

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "sls/constraints.hpp"
#include "sls/model/domain.hpp"
#include "sls/score/calculation/score_calculator.hpp"
#include "sls/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace sls;
namespace opy = optimaru::python;

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Sports league scheduling — optimaru engine-backed C++ wrapper "
            "exposed to Python";

    opy::bind_score<Score>(m);

    py::class_<Team>(m, "Team", py::module_local())
            .def(py::init([](std::string id, std::string name) {
                     Team t;
                     t.id = std::move(id);
                     t.name = std::move(name);
                     return t;
                 }),
                 py::arg("id"), py::arg("name") = "")
            .def_readwrite("id", &Team::id)
            .def_readwrite("name", &Team::name);

    py::class_<Round>(m, "Round", py::module_local())
            .def(py::init([](int index, bool weekendOrHoliday) {
                     Round r;
                     r.index = index;
                     r.weekendOrHoliday = weekendOrHoliday;
                     return r;
                 }),
                 py::arg("index"), py::arg("weekend_or_holiday") = false)
            .def_readwrite("index", &Round::index)
            .def_readwrite("weekend_or_holiday", &Round::weekendOrHoliday);

    py::class_<Match>(m, "Match", py::module_local())
            .def(py::init([](std::string id, int homeTeam, int awayTeam, bool classicMatch,
                             int round) {
                     Match match;
                     match.id = std::move(id);
                     match.homeTeam = homeTeam;
                     match.awayTeam = awayTeam;
                     match.classicMatch = classicMatch;
                     match.round = round;
                     return match;
                 }),
                 py::arg("id"), py::arg("home_team"), py::arg("away_team"),
                 py::arg("classic_match") = false, py::arg("round") = -1)
            .def_readwrite("id", &Match::id)
            .def_readwrite("home_team", &Match::homeTeam)
            .def_readwrite("away_team", &Match::awayTeam)
            .def_readwrite("classic_match", &Match::classicMatch)
            .def_readwrite("round", &Match::round);

    py::class_<LeagueSchedule>(m, "LeagueSchedule", py::module_local())
            .def(py::init([](std::vector<Team> teams, std::vector<Round> rounds,
                             std::vector<Match> matches,
                             std::vector<std::vector<int>> distanceToTeam) {
                     LeagueSchedule s;
                     s.teams = std::move(teams);
                     s.rounds = std::move(rounds);
                     s.matches = std::move(matches);
                     s.distanceToTeam = std::move(distanceToTeam);
                     return s;
                 }),
                 py::arg("teams"), py::arg("rounds"), py::arg("matches"),
                 py::arg("distance_to_team") = std::vector<std::vector<int>>{})
            // NOTE: element access on these list attributes returns copies (the
            // pybind11 std::vector value conversion); use set_assignment for
            // bulk round writes.
            .def_readwrite("teams", &LeagueSchedule::teams)
            .def_readwrite("rounds", &LeagueSchedule::rounds)
            .def_readwrite("matches", &LeagueSchedule::matches)
            .def_readwrite("distance_to_team", &LeagueSchedule::distanceToTeam)
            .def_readonly("score", &LeagueSchedule::score)
            .def("team_count", &LeagueSchedule::teamCount)
            .def("round_count", &LeagueSchedule::roundCount)
            .def("match_count", &LeagueSchedule::matchCount)
            // Convenience: the current round (value) per match (the solution).
            .def("assignment",
                 [](const LeagueSchedule& s) {
                     std::vector<int> a;
                     a.reserve(s.matches.size());
                     for (const Match& match : s.matches) a.push_back(match.round);
                     return a;
                 })
            // Bulk write of the decision variable (match access via .matches
            // returns copies, so per-match writes would be lost).
            .def(
                    "set_assignment",
                    [](LeagueSchedule& s, const std::vector<int>& a) {
                        if (a.size() != s.matches.size())
                            throw py::value_error("assignment length must equal the match count");
                        const int roundCount = s.roundCount();
                        for (std::size_t i = 0; i < a.size(); ++i) {
                            if (a[i] < -1 || a[i] >= roundCount)
                                throw py::value_error("match " + s.matches[i].id + ": round " +
                                                      std::to_string(a[i]) +
                                                      " is out of range -1.." +
                                                      std::to_string(roundCount - 1));
                        }
                        for (std::size_t i = 0; i < a.size(); ++i) s.matches[i].round = a[i];
                    },
                    py::arg("assignment"));

    // Every Python entry point that scores or solves prepares the schedule again
    // (ScoreCalculator::refresh): teams, rounds, matches and distances are writable
    // fields, and the C++ `prepared` flag cannot see them change.
    m.def(
            "calculate_score",
            [](LeagueSchedule& schedule) {
                ScoreCalculator::refresh(schedule);
                return ScoreCalculator::score(schedule);
            },
            py::arg("schedule"), "Full recompute of the score (also stores schedule.score).");
    // constraint_costs() is the only per-constraint surface.

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight)
            // Nearby selection over matches sharing a team (0 = auto: 4 * teams;
            // negative disables it) and how often a swap partner is drawn from it.
            .def_readwrite("nearby_size", &Solver::Config::nearby_size)
            .def_readwrite("nearby_probability", &Solver::Config::nearby_probability)
            // Tournament size of the travel-guided entity selection (1 = uniform).
            .def_readwrite("costliest_match_sample", &Solver::Config::costliest_match_sample)
            // KempeChainMove: two rounds trade a ring of matches (cpp/sls/move/custom/).
            .def_readwrite("kempe_chain_moves", &Solver::Config::kempe_chain_moves);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: sets match.round and schedule.score. The GIL is
            // released so parallel multi-start workers can fire on_new_best.
            .def("solve", py::overload_cast<LeagueSchedule&>(&Solver::solve), py::arg("schedule"),
                 py::call_guard<py::gil_scoped_release>())
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.sports_league_scheduling.constraints). The picks replace the defaults; None
            // keeps them. A name may be picked several times: every pick is its
            // own instance (a fresh copy of the default component) with its own
            // knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, LeagueSchedule& schedule, const py::object& constraints) {
                        ScoreCalculator::refresh(schedule);
                        opy::solve_with_constraints(
                                solver, schedule, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly.
    opy::bind_constraints<LeagueSchedule>(
            m, "schedule", [] { return defaultConstraints(); }, &ScoreCalculator::refresh);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs(). A value is a round index.
    opy::PlacementNames<LeagueSchedule> names;
    names.noun = "match";
    names.element = [](const LeagueSchedule& s, int i) {
        return py::cast(s.matches[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const LeagueSchedule& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(s.rounds[static_cast<std::size_t>(v)].index);
    };
    opy::bind_placement_analysis<LeagueSchedule, Score>(m, "schedule",
                                                        opy::placement_objective<LeagueSchedule>(
                                                                [] {
                                                                    {
                                                                        return defaultConstraints();
                                                                    }
                                                                },
                                                                &ScoreCalculator::refresh),
                                                        names);
}
