// A function of a Python model (the cost of a constraint, or the distance): the
// caller's Python function and, when there is one, its native copy, a compiled C
// function that gives the same numbers without Python.
//
// The Python function is always there and is the reference. The native copy is
// asked first; where its answer cannot be a cost (NaN, which is how it says that
// it has none, an infinite value, or a negative one on the hard level) the Python
// function is asked for that one evaluation, with the GIL taken: its value counts,
// or its exception ends the solve.
#ifndef MODELING_COST_FUNCTION_HPP
#define MODELING_COST_FUNCTION_HPP

#include <pybind11/pybind11.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "modeling/model.hpp"
#include "optimaru/score/constraint/preview_pieces.hpp"
#include "optimaru/score/levels.hpp"

namespace modeling {

namespace py = pybind11;

// The C functions a native copy can be. They are called from several threads at
// once, without the GIL. `scenario` is the number of the scenario, 0 for a
// constraint without a risk, and `data` the address given with the function.
//
// fn(unit, members), or fn(unit, members, scenario):
using NativeUnitCost = double (*)(int unit, const int* members, int count, int scenario,
                                  const void* data);
// fn(solution), or fn(solution, scenario). Of an assignment: `count` entities,
// members[e] the value of entity e or -1 (None), `starts` null. Of lists: `count`
// lists, list l being members[starts[l]] .. members[starts[l + 1] - 1].
using NativeGlobalCost = double (*)(const int* members, const int* starts, int count, int scenario,
                                    const void* data);
// distance(a, b)
using NativeDistance = double (*)(int a, int b, const void* data);

// A callable's answer as a cost: a finite number, and not negative on the hard
// level (a hard cost is a violation: a negative one would cancel another).
inline double checked_cost(const py::handle& result, const std::string& name,
                           optimaru::Level level) {
    if (!PyNumber_Check(result.ptr())) {
        throw py::type_error("constraint '" + name + "' returned a " +
                             py::type::of(result).attr("__name__").cast<std::string>() +
                             ": a cost is a number");
    }
    const double value = py::float_(py::reinterpret_borrow<py::object>(result));
    if (!std::isfinite(value)) {
        throw std::invalid_argument("constraint '" + name + "' returned " +
                                    py::repr(result).cast<std::string>() +
                                    ": a cost must be finite");
    }
    if (level == optimaru::Level::Hard && value < 0.0) {
        throw std::invalid_argument("constraint '" + name + "' returned " +
                                    py::repr(result).cast<std::string>() +
                                    " on the hard level: a hard cost must be 0 or more");
    }
    return value;
}

inline py::list to_list(const std::vector<int>& members) {
    py::list out(members.size());
    for (std::size_t i = 0; i < members.size(); ++i) out[i] = py::int_(members[i]);
    return out;
}

// A list of the model, or the candidate a preview has in its place.
inline const std::vector<int>& list_of(const ListSolution& s, std::size_t list,
                                       const optimaru::PreviewedUnit* changes, int count) {
    const std::vector<int>* members = &s.lists[list];
    for (int c = 0; c < count; ++c) {
        if (changes[c].unit == static_cast<int>(list)) members = changes[c].members;
    }
    return *members;
}

// The solution as a global function sees it: the value per entity (None =
// unassigned or not placed), or the lists (the pool left out), with a preview's
// candidate lists in place of the current ones. First for Python, then for C.
inline py::list solution_view(const AssignmentSolution& s, const optimaru::PreviewedUnit*, int) {
    py::list out(s.values.size());
    for (std::size_t e = 0; e < s.values.size(); ++e) {
        const int value = s.values[e];
        out[e] = value < 0 || value == s.none ? py::none() : py::object(py::int_(value));
    }
    return out;
}

inline py::list solution_view(const ListSolution& s, const optimaru::PreviewedUnit* changes,
                              int count) {
    const std::size_t lists = s.lists.size() - (s.pool >= 0 ? 1 : 0);
    py::list out(lists);
    for (std::size_t l = 0; l < lists; ++l) out[l] = to_list(list_of(s, l, changes, count));
    return out;
}

struct FlatSolution {
    std::vector<int> members;
    std::vector<int> starts;  // empty for an assignment
    int count = 0;

    void set(const AssignmentSolution& s, const optimaru::PreviewedUnit*, int) {
        members = s.values;
        for (int& value : members) {
            if (value == s.none) value = -1;
        }
        count = static_cast<int>(members.size());
    }
    void set(const ListSolution& s, const optimaru::PreviewedUnit* changes, int changed) {
        members.clear();
        starts.assign(1, 0);
        count = static_cast<int>(s.lists.size()) - (s.pool >= 0 ? 1 : 0);
        for (std::size_t l = 0; l < static_cast<std::size_t>(count); ++l) {
            const std::vector<int>& list = list_of(s, l, changes, changed);
            members.insert(members.end(), list.begin(), list.end());
            starts.push_back(static_cast<int>(members.size()));
        }
    }
};

// The ModelSpec (solver.hpp) keeps these for the whole solve, and with them the
// references to the Python objects. The constraints (constraints.hpp) only point
// to them: they are made and destroyed on the starts' threads, which do not hold
// the GIL and so may not touch a reference count. Hence no copies.
struct CostFunction {
    std::string name;
    optimaru::Level level = optimaru::Level::Soft;
    py::object fn = py::none();
    py::tuple scenarios;             // what a function with a risk is asked for, in order
    std::size_t scenario_count = 0;  // their number, for a thread without the GIL
    bool batch = false;              // one call of `fn` returns every scenario's cost
    // The native copy: the address of the C function (0: there is none), of its
    // data, and the Python object that keeps both alive.
    std::uintptr_t address = 0;
    std::uintptr_t data = 0;
    py::object keep;

    CostFunction() = default;
    CostFunction(CostFunction&&) = default;
    CostFunction& operator=(CostFunction&&) = default;

    bool is_native() const { return address != 0; }

    // fn(unit, members)
    double unit_cost(int unit, const std::vector<int>& members) const {
        return ask([&] { return native_unit_cost(unit, members, 0); },
                   [&] { return fn(unit, to_list(members)); });
    }
    // fn(unit, members, scenario), one cost per scenario
    std::vector<double> unit_costs(int unit, const std::vector<int>& members) const {
        if (!is_native()) return python_costs(unit, to_list(members));
        return native_costs(
                [&](int s) { return native_unit_cost(unit, members, s); },
                [&](const py::object& scenario) { return fn(unit, to_list(members), scenario); });
    }
    // fn(solution); `changes`: the `count` lists a preview has in place of the current
    // ones; `flat`: the caller's, whose memory serves one evaluation after another
    template <typename Solution>
    double global_cost(const Solution& solution, const optimaru::PreviewedUnit* changes, int count,
                       FlatSolution& flat) const {
        return ask(
                [&] {
                    flat.set(solution, changes, count);
                    return native_global_cost(flat, 0);
                },
                [&] { return fn(solution_view(solution, changes, count)); });
    }
    // fn(solution, scenario), one cost per scenario
    template <typename Solution>
    std::vector<double> global_costs(const Solution& solution,
                                     const optimaru::PreviewedUnit* changes, int count,
                                     FlatSolution& flat) const {
        if (!is_native()) return python_costs(solution_view(solution, changes, count));
        flat.set(solution, changes, count);
        return native_costs([&](int s) { return native_global_cost(flat, s); },
                            [&](const py::object& scenario) {
                                return fn(solution_view(solution, changes, count), scenario);
                            });
    }
    // distance(a, b)
    double between(int a, int b) const {
        return ask([&] { return call<NativeDistance>(a, b); }, [&] { return fn(a, b); });
    }

private:
    template <typename Function, typename... Args>
    double call(Args... args) const {
        return reinterpret_cast<Function>(address)(args..., reinterpret_cast<const void*>(data));
    }
    double native_unit_cost(int unit, const std::vector<int>& members, int scenario) const {
        return call<NativeUnitCost>(unit, members.data(), static_cast<int>(members.size()),
                                    scenario);
    }
    double native_global_cost(const FlatSolution& flat, int scenario) const {
        return call<NativeGlobalCost>(flat.members.data(),
                                      flat.starts.empty() ? nullptr : flat.starts.data(),
                                      flat.count, scenario);
    }

    // One evaluation: the native copy's answer when it can be a cost, else the
    // Python function's. A model with a constraint that is only Python is solved
    // with the GIL held (solver.hpp), so its functions are called as they are.
    template <typename Native, typename Python>
    double ask(const Native& native, const Python& python) const {
        if (!is_native()) return checked_cost(python(), name, level);
        const double value = native();
        if (std::isfinite(value) && !(level == optimaru::Level::Hard && value < 0.0)) return value;
        const py::gil_scoped_acquire gil;
        return checked_cost(python(), name, level);
    }
    template <typename Native, typename Python>
    std::vector<double> native_costs(const Native& native, const Python& python) const {
        std::vector<double> out(scenario_count);
        for (std::size_t s = 0; s < out.size(); ++s) {
            out[s] = ask([&] { return native(static_cast<int>(s)); },
                         [&] { return python(scenarios[s]); });
        }
        return out;
    }
    // `fn(args..., scenario)` per scenario, or the batched `fn(args...)` returning
    // one cost per scenario.
    template <typename... Args>
    std::vector<double> python_costs(const Args&... args) const {
        const std::size_t count = scenario_count;
        std::vector<double> out;
        out.reserve(count);
        if (batch) {
            const py::object result = fn(args...);
            const py::sequence costs = py::reinterpret_borrow<py::sequence>(result);
            if (!py::isinstance<py::sequence>(result) || costs.size() != count) {
                throw std::invalid_argument("constraint '" + name +
                                            "' is batched: it must return one cost per scenario (" +
                                            std::to_string(count) + ")");
            }
            for (std::size_t s = 0; s < count; ++s) {
                out.push_back(checked_cost(costs[s], name, level));
            }
        } else {
            for (std::size_t s = 0; s < count; ++s) {
                out.push_back(checked_cost(fn(args..., scenarios[s]), name, level));
            }
        }
        return out;
    }
};

}  // namespace modeling

#endif  // MODELING_COST_FUNCTION_HPP
