// What a cost library is written with: cost functions of a Python model in C++, compiled and loaded
// by optimaru.modeling.build_costs (optimaru/modeling/_cost_library.py). It is one source file:
//
//   OPTIMARU_COST(capacity, vehicle, visits, data) {
//       double load = 0;
//       for (int visit : visits) load += data.demand[visit];
//       return std::max(0.0, load - data.capacity);
//   }
//
// It includes nothing for that: build_costs gives the compiler a header of its own before the
// source, which includes this one and declares `struct Data`, the entries of its data= by name.
//
//   OPTIMARU_COST(name, unit, members, data)
//       The cost of a unit and its members: fn(unit, members) in Python.
//   OPTIMARU_SCENARIO_COST(name, unit, members, scenario, data)
//       The same in one scenario, given by its number: fn(unit, members, scenario).
//
// `name` is what Python asks for, the other names are the body's. The body runs on several threads
// at once, whose stacks are small: a large array belongs in a std::vector. When it throws or comes
// to NaN there is no cost, and optimaru asks the Python function for this one evaluation. Where
// that is usual, `return NAN`: a throw takes thousands of times as long. An index that is out of
// range throws, so nothing is read past an end; -DOPTIMARU_COST_UNCHECKED takes that check out.
//
// The standard library is all this needs. The engine calls a cost as a C function, so nothing of
// the engine is compiled into a library.
#ifndef MODELING_COST_LIBRARY_HPP
#define MODELING_COST_LIBRARY_HPP

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace optimaru {

namespace detail {

[[noreturn]] inline void out_of_range(const char* what, long long index, long long size) {
    throw std::out_of_range(std::string(what) + " " + std::to_string(index) + ", but there are " +
                            std::to_string(size));
}

inline void check_index([[maybe_unused]] const char* what, [[maybe_unused]] long long index,
                        [[maybe_unused]] long long size) {
#if !defined(OPTIMARU_COST_UNCHECKED)
    // One comparison for both ends: a negative number is a very large one without its sign.
    using Unsigned = unsigned long long;
    if (static_cast<Unsigned>(index) >= static_cast<Unsigned>(size))
        out_of_range(what, index, size);
#endif
}

// Why the last cost of this thread was NaN.
inline thread_local char cost_error[256] = "";

inline void keep_error(const char* text) noexcept {
    std::snprintf(cost_error, sizeof cost_error, "%s", text);
}

}  // namespace detail

// ---------------------------------------------------------------------------
// The arrays of Data
// ---------------------------------------------------------------------------
// Python fills them in, so their members and the order of these are the layout
// that _cost_library.py documents (there: _Array, _Table and _Rows).

// Numbers in a row: a list, a row of a table, the members of a unit.
template <typename T>
class Array {
public:
    constexpr Array(const T* data, long long size) : data_(data), size_(size) {}

    long long size() const { return size_; }
    bool empty() const { return size_ == 0; }
    const T& operator[](long long index) const {
        detail::check_index("index", index, size_);
        return data_[index];
    }
    const T& front() const { return (*this)[0]; }
    const T& back() const { return (*this)[size_ - 1]; }
    const T* data() const { return data_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }

private:
    const T* data_;
    long long size_;
};

using Members = Array<int>;

// Rows of one length, an array with two dimensions: table[row][col].
template <typename T>
class Table {
public:
    long long cols() const { return cols_; }
    long long size() const { return rows_; }
    Array<T> operator[](long long row) const {
        detail::check_index("row", row, rows_);
        return {data_ + row * cols_, cols_};
    }

private:
    const T* data_;
    long long rows_;
    long long cols_;
};

// The rows of a list of lists, which may have different lengths: rows[row][col].
template <typename T>
class Rows {
public:
    long long size() const { return rows_; }
    Array<T> operator[](long long row) const {
        detail::check_index("row", row, rows_);
        return {data_ + starts_[row], starts_[row + 1] - starts_[row]};
    }

private:
    const T* data_;
    const long long* starts_;  // one more than there are rows: each ends where the next one starts
    long long rows_;
};

// ---------------------------------------------------------------------------
// Costs
// ---------------------------------------------------------------------------

// What `body` returns, or NaN when it has no cost to give, with the reason kept for the thread.
template <typename Body>
double cost_or_nan(const Body& body) noexcept {
    try {
        const double cost = body();
        if (!std::isnan(cost)) return cost;
        detail::keep_error("the function returned NaN");
    } catch (const std::exception& error) {
        detail::keep_error(error.what());
    } catch (...) {
        detail::keep_error("the function threw something that is not a std::exception");
    }
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace optimaru

// The engine's other two functions, a cost of the whole solution (scope="global") and a distance,
// have no macro. They are C functions with the signature that _cost_library.py gives, and Python
// finds one of them by its plain name:
//
//   extern "C" OPTIMARU_COST_EXPORT double metres(int a, int b, const void* data) {
//       return optimaru::cost_or_nan([&] { return static_cast<const Data*>(data)->road[a][b]; });
//   }
#define OPTIMARU_COST_EXPORT __attribute__((visibility("default")))

// The exported name has a prefix, so that a cost may be called what a function of the C library
// is: time, round. It is pasted here, before a name that is a macro as well is expanded.
#define OPTIMARU_COST(Name, UnitName, MembersName, DataName)                                     \
    OPTIMARU_COST_FUNCTION(optimaru_cost_##Name, optimaru_body_of_##Name, UnitName, MembersName, \
                           /* no name: it is not used */, DataName)
#define OPTIMARU_SCENARIO_COST(Name, UnitName, MembersName, ScenarioName, DataName)              \
    OPTIMARU_COST_FUNCTION(optimaru_cost_##Name, optimaru_body_of_##Name, UnitName, MembersName, \
                           ScenarioName, DataName)

// The C function that the engine calls, and the head of the one with the body.
#define OPTIMARU_COST_FUNCTION(Function, Body, UnitName, MembersName, ScenarioName, DataName)  \
    static double Body(int, ::optimaru::Members, int, const ::Data&);                          \
    extern "C" OPTIMARU_COST_EXPORT double Function(int unit, const int* members, int count,   \
                                                    int scenario, const void* data) noexcept { \
        return ::optimaru::cost_or_nan([=] {                                                   \
            return Body(unit, {members, count}, scenario, *static_cast<const ::Data*>(data));  \
        });                                                                                    \
    }                                                                                          \
    static double Body([[maybe_unused]] int UnitName,                                          \
                       [[maybe_unused]] ::optimaru::Members MembersName,                       \
                       [[maybe_unused]] int ScenarioName, [[maybe_unused]] const ::Data& DataName)

// What a library says of itself, for the header that build_costs writes, once per library: the text
// of its Data, which load_costs compares with the data it is given, and the last error.
#define OPTIMARU_COST_LIBRARY(Layout)                                                      \
    extern "C" OPTIMARU_COST_EXPORT const char* optimaru_costs_layout() { return Layout; } \
    extern "C" OPTIMARU_COST_EXPORT const char* optimaru_costs_error() {                   \
        return ::optimaru::detail::cost_error;                                             \
    }

#endif  // MODELING_COST_LIBRARY_HPP
