// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP
#define OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

#if defined(__GNUG__)
#include <cxxabi.h>
#endif

#include "optimaru/move/custom/batch_move.hpp"
#include "optimaru/move/custom/list_batch_move.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/move/strategies/ruin_recreate/paired_ruin_recreate_move.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair.hpp"
#include "optimaru/move/strategies/ruin_recreate/recreate/repair_pool.hpp"
#include "optimaru/move/strategies/ruin_recreate/ruin_recreate_step.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/solution/element_index.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solution/snapshot.hpp"
#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/utils/random.hpp"

namespace optimaru {

// Move libraries (docs/move-libraries.md): shared libraries with moves of the caller's own,
// compiled apart from the engine and loaded into a running program. One source file is enough:
//
//   #include "optimaru/move/custom/move_library.hpp"
//   #include "ks/model/domain.hpp"
//
//   class Trade final : public optimaru::BatchMove<ks::KnapsackProblem> { ... };
//
//   OPTIMARU_MOVE_LIBRARY(ks::KnapsackProblem, moves, problem) {
//       moves.add_move_operator(std::make_unique<Trade>());
//   }
//
// Whoever loads it (optimaru.moves in Python) calls its one exported function,
// optimaru_move_library(), and puts the MoveLibrary it returns into CustomMoveSettings::libraries.
// Every Solver<Solution> with these settings asks it for its moves once, just before its first
// solve.
//
// A library and the engine share objects by layout alone, so the engine refuses one that was not
// built from the same headers, for the same standard library and solution type, or that runs on
// another copy of the C++ runtime (check_move_library). The engine's Settings are not shared: a
// build may have members of its own in them. The engine itself loads no file.

namespace detail {

template <typename Solution, typename = void>
struct HasSolutionTraits : std::false_type {};
template <typename Solution>
struct HasSolutionTraits<Solution, std::void_t<decltype(SolutionTraits<Solution>::shape)>>
    : std::true_type {};

}  // namespace detail

// What a library adds its moves to: the registrations of Solver, collected here and handed to the
// engine once the library is done. A library can so change nothing else of the search, and one that
// fails half way leaves the engine as it was.
template <typename Solution>
class LibraryMoves {
    static_assert(detail::HasSolutionTraits<Solution>::value,
                  "a move library names the solution type of a use case: include the use case's "
                  "model header (docs/move-libraries.md lists the types and the headers)");

public:
    // `weight`: the move's part of the library share, against the libraries' other moves.
    void add_move_operator(std::unique_ptr<MoveOperator<Solution>> op, double weight = 1.0) {
        moves_.emplace_back(std::move(op), weight);
    }
    // A ruin and a repair as one move (Solver::add_ruin_recreate_move).
    void add_ruin_recreate_move(std::string name, std::unique_ptr<RuinOperator<Solution>> ruin,
                                std::unique_ptr<RepairOperator<Solution>> repair, RuinSize size,
                                double weight = 1.0) {
        pairs_.emplace_back(std::move(name), std::move(ruin), std::move(repair), size, weight);
    }
    // Added to the pools the engine's own ruin and recreate draw from.
    void add_ruin_operator(std::unique_ptr<RuinOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_ruin_operator needs a ruin");
        ruins_.push_back(std::move(op));
    }
    void add_repair_operator(std::unique_ptr<RepairOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_repair_operator needs a repair");
        repairs_.push_back(std::move(op));
    }

private:
    template <typename>
    friend class Solver;

    std::vector<AddedMove<Solution>> moves_;
    std::vector<AddedPair<Solution>> pairs_;
    std::vector<std::unique_ptr<RuinOperator<Solution>>> ruins_;
    std::vector<std::unique_ptr<RepairOperator<Solution>>> repairs_;
};

// What a library was built with, as one string that two builds must share. Put together by the
// preprocessor, so that every image has its own:
//
//   stdlib    the standard library and the settings that change the layout of its types
//   headers   OPTIMARU_HEADERS_ID (optimaru/_headers.py); "unset" in a build that names none, such
//   as
//             this repository's CMake build
#define OPTIMARU_MOVE_LIBRARY_TEXT_(text) #text
#define OPTIMARU_MOVE_LIBRARY_TEXT(text) OPTIMARU_MOVE_LIBRARY_TEXT_(text)

#if defined(_LIBCPP_VERSION)
#define OPTIMARU_MOVE_LIBRARY_STDLIB \
    "libc++;stdlib_abi=" OPTIMARU_MOVE_LIBRARY_TEXT(_LIBCPP_ABI_VERSION)
#elif defined(__GLIBCXX__)
#if defined(_GLIBCXX_DEBUG)
#define OPTIMARU_MOVE_LIBRARY_STDLIB_DEBUG "1"
#else
#define OPTIMARU_MOVE_LIBRARY_STDLIB_DEBUG "0"
#endif
#define OPTIMARU_MOVE_LIBRARY_STDLIB               \
    "libstdc++;cxx11=" OPTIMARU_MOVE_LIBRARY_TEXT( \
            _GLIBCXX_USE_CXX11_ABI) ";debug=" OPTIMARU_MOVE_LIBRARY_STDLIB_DEBUG
#else
#define OPTIMARU_MOVE_LIBRARY_STDLIB "unknown"
#endif

#if defined(OPTIMARU_HEADERS_ID)
#define OPTIMARU_MOVE_LIBRARY_HEADERS OPTIMARU_MOVE_LIBRARY_TEXT(OPTIMARU_HEADERS_ID)
#else
#define OPTIMARU_MOVE_LIBRARY_HEADERS "unset"
#endif

#define OPTIMARU_MOVE_LIBRARY_BUILD \
    "stdlib=" OPTIMARU_MOVE_LIBRARY_STDLIB ";headers=" OPTIMARU_MOVE_LIBRARY_HEADERS

// The addresses an image binds for three entries of the C++ runtime. Two copies of the runtime in
// one process, or a library with its own allocation functions, give different ones; freeing the
// other side's memory or throwing an exception across is then not safe. Spelled out where it is
// used, so that every image reports its own.
inline constexpr int kMoveLibraryRuntimeAddresses = 3;
#define OPTIMARU_MOVE_LIBRARY_RUNTIME(addresses)                                     \
    ((addresses)[0] = reinterpret_cast<::std::uintptr_t>(&typeid(::std::exception)), \
     (addresses)[1] = reinterpret_cast<::std::uintptr_t>(                            \
             static_cast<void* (*)(::std::size_t)>(&::operator new)),                \
     (addresses)[2] = reinterpret_cast<::std::uintptr_t>(                            \
             static_cast<void (*)(void*) noexcept>(&::operator delete)))

namespace detail {

template <typename... Types>
constexpr std::uint64_t layout_of() {
    std::uint64_t layout = 0;
    for (const std::size_t part : {(sizeof(Types) * 128 + alignof(Types))...}) {
        layout = layout * 1000003 + part;
    }
    return layout;
}

}  // namespace detail

// One number for the sizes of what a library and an engine share: catches a compiler flag that
// changes a layout but no name in the build string.
template <typename Solution>
constexpr std::uint64_t move_library_layout() {
    return detail::layout_of<std::string, std::function<bool()>, std::vector<int>,
                             std::shared_ptr<void>, std::mt19937_64, Score, Neighborhoods, Solution,
                             Editor<Solution>, OperatorContext<Solution>, RepairContext<Solution>,
                             LibraryMoves<Solution>>();
}

// "OML1", and the version of MoveLibrary itself: another version is refused before any other field
// is read.
inline constexpr std::uint32_t kMoveLibraryMagic = 0x314C4D4F;
inline constexpr std::uint32_t kMoveLibraryVersion = 1;

// What a library hands the engine, filled in by OPTIMARU_MOVE_LIBRARY. The library must stay loaded
// for the life of the process: solvers hold objects whose code is the library's.
struct MoveLibrary {
    std::uint32_t magic;
    std::uint32_t version;
    // Text first, so that a loader in another language can read it: OPTIMARU_MOVE_LIBRARY_BUILD,
    // the source file, and the solution type, for a reader ("ks::KnapsackProblem") and as the
    // compiler names it (compared as text, because each image has its own typeid).
    const char* build;
    const char* source;
    const char* solution;
    const char* solution_type;
    // move_library_layout of that type.
    std::uint64_t layout;
    // Writes kMoveLibraryRuntimeAddresses addresses.
    void (*runtime)(std::uintptr_t* addresses);
    // Adds the library's moves to `moves` (a LibraryMoves<Solution>*) for an engine about to solve
    // `solution` (a const Solution*). No exception leaves it: 0 = added, 1 = the library refused an
    // argument (std::invalid_argument), 2 = any other failure, with the reason in `error` (at most
    // error_size bytes, the terminator included).
    int (*add_moves)(void* moves, const void* solution, char* error, std::size_t error_size);
};

namespace detail {

// `text` into the caller's buffer, cut to what fits.
inline void copy_error(const char* text, char* error, std::size_t size) noexcept {
    if (error == nullptr || size == 0) return;
    const std::size_t length = std::min(std::strlen(text), size - 1);
    std::memcpy(error, text, length);
    error[length] = '\0';
}

// Runs `add` and turns whatever it throws into the status and text of MoveLibrary::add_moves.
template <typename Add>
int run_move_library(char* error, std::size_t error_size, Add&& add) noexcept {
    try {
        add();
        return 0;
    } catch (const std::invalid_argument& refused) {
        copy_error(refused.what(), error, error_size);
        return 1;
    } catch (const std::exception& failed) {
        copy_error(failed.what(), error, error_size);
        return 2;
    } catch (...) {
        copy_error("it threw something that is not a std::exception", error, error_size);
        return 2;
    }
}

// A typeid name as the source spells the type, where the ABI mangles it.
inline std::string readable_type(const char* name) {
#if defined(__GNUG__)
    int status = 0;
    const std::unique_ptr<char, void (*)(void*)> text(
            abi::__cxa_demangle(name, nullptr, nullptr, &status), std::free);
    if (status == 0 && text) return text.get();
#endif
    return name;
}

[[noreturn]] inline void refuse_move_library(const MoveLibrary& library, const std::string& why) {
    throw std::invalid_argument(std::string("the move library ") + library.source + " (for " +
                                library.solution + ") cannot be used: " + why);
}

// The last field of a build string: "knapsack_0123456789abcdef" (optimaru/_headers.py).
inline std::string build_headers(const char* build) {
    const std::string text = build;
    return text.substr(text.rfind('=') + 1);
}

// Whose they are: "knapsack". Nothing when the id does not say.
inline std::string headers_owner(const std::string& headers) {
    const std::size_t end = headers.rfind('_');
    return end == std::string::npos ? "" : headers.substr(0, end);
}

}  // namespace detail

// Throws std::invalid_argument, naming the first difference, for a library this engine cannot share
// objects with, whatever the solution type.
inline void check_move_library_build(const MoveLibrary* library) {
#if defined(_WIN32)
    static_cast<void>(library);
    throw std::invalid_argument("move libraries are not supported on Windows yet");
#else
    if (library == nullptr || library->magic != kMoveLibraryMagic) {
        throw std::invalid_argument(
                "not a move library: OPTIMARU_MOVE_LIBRARY makes one "
                "(optimaru/move/custom/move_library.hpp)");
    }
    if (library->version != kMoveLibraryVersion) {
        throw std::invalid_argument("the move library has version " +
                                    std::to_string(library->version) +
                                    " of the library interface and this engine version " +
                                    std::to_string(kMoveLibraryVersion) +
                                    ": build it again with this engine's headers");
    }
    const char* const ours = OPTIMARU_MOVE_LIBRARY_BUILD;
    if (std::strcmp(library->build, ours) != 0) {
        const std::string theirs = detail::build_headers(library->build);
        const std::string here = detail::build_headers(ours);
        const std::string owner = detail::headers_owner(theirs);
        const std::string this_one = detail::headers_owner(here);
        if (!owner.empty() && !this_one.empty() && owner != this_one) {
            detail::refuse_move_library(*library,
                                        "its moves are for " + owner + " and this is " + this_one);
        }
        detail::refuse_move_library(
                *library,
                std::string("it was built as \"") + library->build + "\" and this engine as \"" +
                        ours + "\": " +
                        (theirs == here ? "build it with a compiler that has this engine's "
                                          "standard library"
                                        : "build it again for this installation"));
    }
    std::uintptr_t library_runtime[kMoveLibraryRuntimeAddresses] = {};
    std::uintptr_t engine_runtime[kMoveLibraryRuntimeAddresses] = {};
    library->runtime(library_runtime);
    OPTIMARU_MOVE_LIBRARY_RUNTIME(engine_runtime);
    if (library_runtime[0] != engine_runtime[0]) {
        detail::refuse_move_library(
                *library,
                "it runs on another copy of the C++ runtime than this engine (a prebuilt package "
                "that carries its own runtime takes no move library: install optimaru from source "
                "on this machine, so that both use the system's)");
    }
    if (library_runtime[1] != engine_runtime[1] || library_runtime[2] != engine_runtime[2]) {
        detail::refuse_move_library(*library,
                                    "it has allocation functions of its own (operator new, "
                                    "operator delete), and memory passes between it and the "
                                    "engine");
    }
#endif
}

// check_move_library_build, plus the solution type and the layout of what both sides share.
template <typename Solution>
void check_move_library(const MoveLibrary* library) {
    check_move_library_build(library);
    const char* const ours = typeid(Solution).name();
    if (std::strcmp(library->solution_type, ours) != 0) {
        detail::refuse_move_library(
                *library,
                "this solve searches a " + detail::readable_type(ours) + ", another solution type");
    }
    constexpr std::uint64_t layout = move_library_layout<Solution>();
    if (library->layout != layout) {
        detail::refuse_move_library(*library,
                                    "a compiler flag it was built with changes the layout of the "
                                    "engine's types: build it with the engine's compiler settings");
    }
}

// Every library of `settings`, checked for an engine of `Solution`.
template <typename Solution>
void check_move_libraries(const CustomMoveSettings& settings) {
    for (const MoveLibrary* library : settings.libraries) check_move_library<Solution>(library);
}

// The moves `library` adds for an engine about to solve `solution`. Throws what check_move_library
// throws, std::invalid_argument for an argument the library refused, and std::runtime_error for any
// other failure in it.
template <typename Solution>
LibraryMoves<Solution> library_moves(const MoveLibrary* library, const Solution& solution) {
    check_move_library<Solution>(library);
    LibraryMoves<Solution> moves;
    char error[512] = "";
    const int status = library->add_moves(&moves, &solution, error, sizeof error);
    if (status == 0) return moves;
    const std::string what =
            std::string("the move library ") + library->source + " did not add its moves: " + error;
    if (status == 1) throw std::invalid_argument(what);
    throw std::runtime_error(what);
}

}  // namespace optimaru

// OPTIMARU_MOVE_LIBRARY(SolutionType, moves, solution) { ... }
//
// Makes its source file a move library. Once per library, at global scope. `SolutionType` is the
// use case's solution; the other two are the names the body uses:
//
//   moves      LibraryMoves<SolutionType>&, what the moves are added to
//   solution   const SolutionType&, the solution the engine starts from (possibly unassigned); a
//   move
//              may keep a reference to it
//
// The body runs once per engine, on the starts' threads at the same time, so globals must be safe
// to use from several threads. Keep the state of one search in the move objects, which are made
// anew for every engine. An engine keeps its moves, so another solution needs another Solver
// (solve() throws std::logic_error otherwise).
#define OPTIMARU_MOVE_LIBRARY_EXPORT __attribute__((visibility("default")))

#define OPTIMARU_MOVE_LIBRARY(SolutionType, MovesName, SolutionName)                               \
    static void optimaru_move_library_body(::optimaru::LibraryMoves<SolutionType>&,                \
                                           const SolutionType&);                                   \
    static int optimaru_move_library_add(void* to, const void* from, char* error,                  \
                                         ::std::size_t error_size) noexcept {                      \
        return ::optimaru::detail::run_move_library(error, error_size, [to, from] {                \
            optimaru_move_library_body(*static_cast<::optimaru::LibraryMoves<SolutionType>*>(to),  \
                                       *static_cast<const SolutionType*>(from));                   \
        });                                                                                        \
    }                                                                                              \
    static void optimaru_move_library_runtime(::std::uintptr_t* addresses) {                       \
        OPTIMARU_MOVE_LIBRARY_RUNTIME(addresses);                                                  \
    }                                                                                              \
    extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT const ::optimaru::MoveLibrary*                         \
    optimaru_move_library() {                                                                      \
        static constexpr ::std::uint64_t layout = ::optimaru::move_library_layout<SolutionType>(); \
        static const ::std::string& solution = *new ::std::string(                                 \
                ::optimaru::detail::readable_type(typeid(SolutionType).name()));                   \
        static const ::optimaru::MoveLibrary library = {::optimaru::kMoveLibraryMagic,             \
                                                        ::optimaru::kMoveLibraryVersion,           \
                                                        OPTIMARU_MOVE_LIBRARY_BUILD,               \
                                                        __FILE__,                                  \
                                                        solution.c_str(),                          \
                                                        typeid(SolutionType).name(),               \
                                                        layout,                                    \
                                                        &optimaru_move_library_runtime,            \
                                                        &optimaru_move_library_add};               \
        return &library;                                                                           \
    }                                                                                              \
    static void optimaru_move_library_body(                                                        \
            [[maybe_unused]] ::optimaru::LibraryMoves<SolutionType>& MovesName,                    \
            [[maybe_unused]] const SolutionType& SolutionName)

#endif  // OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP
