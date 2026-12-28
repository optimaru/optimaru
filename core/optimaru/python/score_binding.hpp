// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_SCORE_BINDING_HPP
#define OPTIMARU_PYTHON_SCORE_BINDING_HPP

// Binds `<pkg>._core.Score` for a use case that reports the engine's Score or HardMediumSoftScore.

#include <pybind11/pybind11.h>

#include <string>
#include <type_traits>

#include "optimaru/score/hard_medium_soft_score.hpp"
#include "optimaru/score/score.hpp"

namespace optimaru {
namespace python {

// Binds the module's Score class: the levels as read-only attributes, is_feasible(), str() and
// repr(). Returns the class for further definitions:
//
//   opy::bind_score<Score>(m);
//   opy::bind_score<Score>(m).def(pybind11::self == pybind11::self);  // <pybind11/operators.h>
template <typename ScoreT>
pybind11::class_<ScoreT> bind_score(pybind11::module_& m) {
    static_assert(std::is_same_v<ScoreT, Score> || std::is_same_v<ScoreT, HardMediumSoftScore>,
                  "bind_score binds the engine's Score or HardMediumSoftScore only");
    pybind11::class_<ScoreT> score(m, "Score", pybind11::module_local());
    score.def_readonly("hard", &ScoreT::hard);
    if constexpr (std::is_same_v<ScoreT, HardMediumSoftScore>) {
        score.def_readonly("medium", &ScoreT::medium);
    }
    score.def_readonly("soft", &ScoreT::soft)
            .def("is_feasible", &ScoreT::feasible)
            .def("__str__", &ScoreT::str)
            .def("__repr__", [](const ScoreT& s) { return "<Score " + s.str() + ">"; });
    return score;
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_SCORE_BINDING_HPP
