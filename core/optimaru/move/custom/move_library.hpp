// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP
#define OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP

#include <algorithm>
#include <chrono>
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

// ---------------------------------------------------------------------------
// Move libraries (docs/move-libraries.md)
// ---------------------------------------------------------------------------
// A move library is a shared library with moves of the caller's own, built
// apart from the engine and loaded into a running program: one source file
// that includes this header and the use case's model header, defines its moves
// and ends with OPTIMARU_MOVE_LIBRARY:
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
// Whoever loads it (the Python package: optimaru.moves; a C++ program: the
// platform's own loader) calls the one function it exports,
// optimaru_move_library(), and puts the MoveLibrary that returns into
// CustomMoveSettings::libraries. Every Solver<Solution> with these settings
// then asks every library for its moves once, just before its first solve,
// after the build's own move extensions (move/custom/move_extension.hpp):
// every start of a multi-start run, a warm start, a solve with the caller's
// objective. They get a share of the steps of their own
// (CustomMoveSettings::library_share).
//
// A library and the engine are two images compiled at two times, and they
// share objects by layout alone (the Editor, the Settings, the solution). So
// the engine refuses a library that was not built from the same headers, for
// the same standard library and for the engine's solution type, or that runs
// on another copy of the C++ runtime (check_move_library). Nothing here loads
// a file: the engine has no platform code.

namespace detail {

template <typename Solution, typename = void>
struct HasSolutionTraits : std::false_type {};
template <typename Solution>
struct HasSolutionTraits<Solution, std::void_t<decltype(SolutionTraits<Solution>::shape)>>
    : std::true_type {};

}  // namespace detail

// What a library adds its moves to: the registrations of Solver, under the
// same names and with the same refusals, collected here and handed to the
// engine once the library is done. A library gets this and not the Solver, so
// it adds moves and changes nothing else of the use case's search (its
// acceptor, its construction, its stops), and one that fails half way leaves
// the engine as it was.
template <typename Solution>
class LibraryMoves {
    static_assert(detail::HasSolutionTraits<Solution>::value,
                  "a move library names the solution type of a use case: include the use case's "
                  "model header (docs/move-libraries.md lists the types and the headers)");

public:
    explicit LibraryMoves(const Settings& settings) : settings_(&settings) {}

    // A move: its part of the library share against the libraries' other
    // moves is `weight` (Solver::add_move_operator).
    void add_move_operator(std::unique_ptr<MoveOperator<Solution>> op, double weight = 1.0) {
        moves_.emplace_back(std::move(op), weight);
    }
    // A ruin and a repair as one move (Solver::add_ruin_recreate_move).
    void add_ruin_recreate_move(std::string name, std::unique_ptr<RuinOperator<Solution>> ruin,
                                std::unique_ptr<RepairOperator<Solution>> repair, RuinSize size,
                                double weight = 1.0) {
        pairs_.emplace_back(std::move(name), std::move(ruin), std::move(repair), size, weight);
    }
    // A ruin or a repair for the pools the engine's own ruin and recreate
    // draw from (Solver::add_ruin_operator, Solver::add_repair_operator).
    void add_ruin_operator(std::unique_ptr<RuinOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_ruin_operator needs a ruin");
        ruins_.push_back(std::move(op));
    }
    void add_repair_operator(std::unique_ptr<RepairOperator<Solution>> op) {
        if (!op) throw std::invalid_argument("add_repair_operator needs a repair");
        repairs_.push_back(std::move(op));
    }

    // The settings of the engine that asks: its seed (run.seed), which start
    // of a multi-start run it is (construction.start), its limits.
    const Settings& settings() const { return *settings_; }

private:
    template <typename>
    friend class Solver;

    const Settings* settings_;
    std::vector<AddedMove<Solution>> moves_;
    std::vector<AddedPair<Solution>> pairs_;
    std::vector<std::unique_ptr<RuinOperator<Solution>>> ruins_;
    std::vector<std::unique_ptr<RepairOperator<Solution>>> repairs_;
};

// ---------------------------------------------------------------------------
// What a library was built with
// ---------------------------------------------------------------------------
// One string that two builds either share or do not. Only the preprocessor
// puts it together, so it is fixed in the translation unit that names it and
// no other image's copy can take its place:
//
//   abi       the C++ ABI family;
//   stdlib    the standard library and the settings that change the layout of
//             its types (not its version: the compiler of a prebuilt engine is
//             never the caller's);
//   ext_run   whether the build has run settings of its own (settings.hpp,
//             "Extension point"), which are members of Settings;
//   headers   OPTIMARU_HEADERS_ID, the id of the engine's and the use case's
//             headers that the Python package's build gives every extension
//             and every library (optimaru/_headers.py); "unset" in a build
//             that names none, such as this repository's CMake build.
#define OPTIMARU_MOVE_LIBRARY_TEXT_(text) #text
#define OPTIMARU_MOVE_LIBRARY_TEXT(text) OPTIMARU_MOVE_LIBRARY_TEXT_(text)

#if defined(_MSC_VER)
#define OPTIMARU_MOVE_LIBRARY_ABI "msvc"
#else
#define OPTIMARU_MOVE_LIBRARY_ABI "itanium"
#endif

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
#elif defined(_MSC_VER)
#if defined(_DLL)
#define OPTIMARU_MOVE_LIBRARY_STDLIB_LINK "shared"
#else
#define OPTIMARU_MOVE_LIBRARY_STDLIB_LINK "static"
#endif
#define OPTIMARU_MOVE_LIBRARY_STDLIB                   \
    "msvc;iterator_debug=" OPTIMARU_MOVE_LIBRARY_TEXT( \
            _ITERATOR_DEBUG_LEVEL) ";runtime=" OPTIMARU_MOVE_LIBRARY_STDLIB_LINK
#else
#define OPTIMARU_MOVE_LIBRARY_STDLIB "unknown"
#endif

#if defined(OPTIMARU_EXT_RUN)
#define OPTIMARU_MOVE_LIBRARY_EXT_RUN "1"
#else
#define OPTIMARU_MOVE_LIBRARY_EXT_RUN "0"
#endif

#if defined(OPTIMARU_HEADERS_ID)
#define OPTIMARU_MOVE_LIBRARY_HEADERS OPTIMARU_MOVE_LIBRARY_TEXT(OPTIMARU_HEADERS_ID)
#else
#define OPTIMARU_MOVE_LIBRARY_HEADERS "unset"
#endif

#define OPTIMARU_MOVE_LIBRARY_BUILD                                          \
    "abi=" OPTIMARU_MOVE_LIBRARY_ABI ";stdlib=" OPTIMARU_MOVE_LIBRARY_STDLIB \
    ";ext_run=" OPTIMARU_MOVE_LIBRARY_EXT_RUN ";headers=" OPTIMARU_MOVE_LIBRARY_HEADERS

// The addresses an image binds for three entries of the C++ runtime: the type
// information of std::exception and the global allocation functions. A library
// and an engine on one runtime bind the same ones. Two copies of the runtime
// in one process (an extension that carries its own, a runtime linked
// statically) or a library with allocation functions of its own give others:
// memory allocated on one side and freed on the other, or an exception thrown
// through both, is then not safe. Spelled out where it is used, so that every
// image reports its own. Not compared under the MSVC ABI, where the address of
// another module's function is a stub of the module that asks.
inline constexpr int kMoveLibraryRuntimeAddresses = 3;
#if defined(_MSC_VER)
#define OPTIMARU_MOVE_LIBRARY_RUNTIME(addresses) \
    ((addresses)[0] = 0, (addresses)[1] = 0, (addresses)[2] = 0)
#else
#define OPTIMARU_MOVE_LIBRARY_RUNTIME(addresses)                                     \
    ((addresses)[0] = reinterpret_cast<::std::uintptr_t>(&typeid(::std::exception)), \
     (addresses)[1] = reinterpret_cast<::std::uintptr_t>(                            \
             static_cast<void* (*)(::std::size_t)>(&::operator new)),                \
     (addresses)[2] = reinterpret_cast<::std::uintptr_t>(                            \
             static_cast<void (*)(void*) noexcept>(&::operator delete)))
#endif

// The sizes of what a library and an engine share by layout: a second net
// under the build string, for a flag that changes a layout without changing a
// name in it. Evaluated at compile time where it is used, for the same reason.
struct MoveLibrarySizes {
    std::uint32_t pointer;
    std::uint32_t string;
    std::uint32_t function;
    std::uint32_t vector;
    std::uint32_t shared_pointer;
    std::uint32_t generator;
    std::uint32_t time_point;
    std::uint32_t score;
    std::uint32_t settings;
    std::uint32_t neighborhoods;
};
struct MoveLibrarySolutionSizes {
    std::uint32_t solution;
    std::uint32_t solution_alignment;
    std::uint32_t editor;
    std::uint32_t context;
    std::uint32_t repair;
    std::uint32_t library_moves;
};

namespace detail {

template <typename T>
constexpr std::uint32_t size_of() {
    return static_cast<std::uint32_t>(sizeof(T));
}

}  // namespace detail

constexpr MoveLibrarySizes move_library_sizes() {
    return {detail::size_of<void*>(),
            detail::size_of<std::string>(),
            detail::size_of<std::function<bool()>>(),
            detail::size_of<std::vector<int>>(),
            detail::size_of<std::shared_ptr<void>>(),
            detail::size_of<std::mt19937_64>(),
            detail::size_of<std::chrono::steady_clock::time_point>(),
            detail::size_of<Score>(),
            detail::size_of<Settings>(),
            detail::size_of<Neighborhoods>()};
}

template <typename Solution>
constexpr MoveLibrarySolutionSizes move_library_solution_sizes() {
    return {detail::size_of<Solution>(),
            static_cast<std::uint32_t>(alignof(Solution)),
            detail::size_of<Editor<Solution>>(),
            detail::size_of<OperatorContext<Solution>>(),
            detail::size_of<RepairContext<Solution>>(),
            detail::size_of<LibraryMoves<Solution>>()};
}

// "OML1", and the version of MoveLibrary's own layout and meaning: a library
// of another version is refused before any other field is read.
inline constexpr std::uint32_t kMoveLibraryMagic = 0x314C4D4F;
inline constexpr std::uint32_t kMoveLibraryVersion = 1;

// What a library hands the engine: plain data and two functions, filled in by
// OPTIMARU_MOVE_LIBRARY. It stays valid for as long as the library is loaded,
// which has to be the life of the process: the engine's solvers hold objects
// whose code is the library's.
struct MoveLibrary {
    std::uint32_t magic;
    std::uint32_t version;
    // Text first, so that a loader in another language reads it without the
    // rest: OPTIMARU_MOVE_LIBRARY_BUILD in the library; the source file; the
    // solution type the moves are written for, for a reader ("ks::KnapsackProblem")
    // and as the compiler names it (two images hold two copies of a type's
    // typeid, so the names are compared as text).
    const char* build;
    const char* source;
    const char* solution;
    const char* solution_type;
    MoveLibrarySizes sizes;
    MoveLibrarySolutionSizes solution_sizes;
    // Writes kMoveLibraryRuntimeAddresses addresses.
    void (*runtime)(std::uintptr_t* addresses);
    // Adds the library's moves to `moves` (a LibraryMoves<Solution>*) for an
    // engine about to solve `solution` (a const Solution*). No exception
    // leaves it: 0 when they were added, 1 when the library refused an
    // argument (std::invalid_argument), 2 for any other failure, with the
    // reason as text in `error` (at most error_size bytes, the terminator
    // included).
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

// The body of a library's add_moves: runs `add` and turns whatever it throws
// into the status and the text of MoveLibrary::add_moves.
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

// The headers a build string names, which are its last field:
// "knapsack_0123456789abcdef" (optimaru/_headers.py).
inline std::string build_headers(const char* build) {
    const std::string text = build;
    return text.substr(text.rfind('=') + 1);
}

// Whose they are: "knapsack". Nothing when the id does not say.
inline std::string headers_owner(const std::string& headers) {
    const std::size_t end = headers.rfind('_');
    return end == std::string::npos ? "" : headers.substr(0, end);
}

inline void check_library_size(const MoveLibrary& library, const char* name, std::uint32_t theirs,
                               std::uint32_t ours) {
    if (theirs == ours) return;
    refuse_move_library(library, std::string(name) + " has " + std::to_string(theirs) +
                                         " bytes in the library and " + std::to_string(ours) +
                                         " in this engine: build it with the engine's compiler "
                                         "settings");
}

}  // namespace detail

// Refuses a library this engine cannot share its objects with, whatever the
// solution type (std::invalid_argument naming the first difference): not a
// move library, another version of the interface, built from other headers or
// for another standard library, or running on another copy of the C++ runtime.
inline void check_move_library_build(const MoveLibrary* library) {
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
    static constexpr MoveLibrarySizes sizes = move_library_sizes();
    const MoveLibrarySizes& theirs = library->sizes;
    const auto check = [library](const char* name, std::uint32_t a, std::uint32_t b) {
        detail::check_library_size(*library, name, a, b);
    };
    check("a pointer", theirs.pointer, sizes.pointer);
    check("std::string", theirs.string, sizes.string);
    check("std::function", theirs.function, sizes.function);
    check("std::vector", theirs.vector, sizes.vector);
    check("std::shared_ptr", theirs.shared_pointer, sizes.shared_pointer);
    check("std::mt19937_64", theirs.generator, sizes.generator);
    check("a time point", theirs.time_point, sizes.time_point);
    check("Score", theirs.score, sizes.score);
    check("Settings", theirs.settings, sizes.settings);
    check("Neighborhoods", theirs.neighborhoods, sizes.neighborhoods);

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
}

// The whole check an engine of `Solution` makes before it calls a library:
// check_move_library_build, and that the moves are written for this solution
// type.
template <typename Solution>
void check_move_library(const MoveLibrary* library) {
    check_move_library_build(library);
    const char* const ours = typeid(Solution).name();
    if (std::strcmp(library->solution_type, ours) != 0) {
        detail::refuse_move_library(
                *library,
                "this solve searches a " + detail::readable_type(ours) + ", another solution type");
    }
    static constexpr MoveLibrarySolutionSizes sizes = move_library_solution_sizes<Solution>();
    const MoveLibrarySolutionSizes& theirs = library->solution_sizes;
    const auto check = [library](const char* name, std::uint32_t a, std::uint32_t b) {
        detail::check_library_size(*library, name, a, b);
    };
    check("the solution", theirs.solution, sizes.solution);
    check("the solution's alignment", theirs.solution_alignment, sizes.solution_alignment);
    check("Editor", theirs.editor, sizes.editor);
    check("OperatorContext", theirs.context, sizes.context);
    check("RepairContext", theirs.repair, sizes.repair);
    check("LibraryMoves", theirs.library_moves, sizes.library_moves);
}

// Every library of `settings`, checked for an engine of `Solution`.
template <typename Solution>
void check_move_libraries(const CustomMoveSettings& settings) {
    for (const MoveLibrary* library : settings.libraries) check_move_library<Solution>(library);
}

// The moves `library` adds for an engine with these settings that is about to
// solve `solution`. Throws what check_move_library throws, and what the
// library threw: std::invalid_argument for an argument it refused,
// std::runtime_error for anything else.
template <typename Solution>
LibraryMoves<Solution> library_moves(const MoveLibrary* library, const Settings& settings,
                                     const Solution& solution) {
    check_move_library<Solution>(library);
    LibraryMoves<Solution> moves(settings);
    char error[512] = "";
    const int status = library->add_moves(&moves, &solution, error, sizeof error);
    if (status == 0) return moves;
    const std::string what =
            std::string("the move library ") + library->source + " did not add its moves: " + error;
    if (status == 1) throw std::invalid_argument(what);
    throw std::runtime_error(what);
}

}  // namespace optimaru

// ---------------------------------------------------------------------------
// OPTIMARU_MOVE_LIBRARY(SolutionType, moves, solution) { ... }
// ---------------------------------------------------------------------------
// Makes the source file it stands in a move library: the one function the
// library exports and the body that adds the moves, written after it. Once per
// library, at global scope (not inside a namespace). `SolutionType` is the use
// case's solution; the other two are the names the body uses:
//
//   moves      LibraryMoves<SolutionType>&, what the moves are added to;
//   solution   const SolutionType&, the solution the engine is about to solve
//              from (possibly unassigned): its problem data stay where they
//              are for the engine's life, so a move may keep a reference.
//
// The body runs once per engine: once per start of a multi-start run, on the
// starts' threads at the same time, so what the starts share (a global) must
// be safe to use from several threads. State of one search belongs in the move
// objects, which are made anew for every engine.
#if defined(_WIN32)
#define OPTIMARU_MOVE_LIBRARY_EXPORT __declspec(dllexport)
#else
#define OPTIMARU_MOVE_LIBRARY_EXPORT __attribute__((visibility("default")))
#endif

#define OPTIMARU_MOVE_LIBRARY(SolutionType, MovesName, SolutionName)                              \
    static void optimaru_move_library_body(::optimaru::LibraryMoves<SolutionType>&,               \
                                           const SolutionType&);                                  \
    static int optimaru_move_library_add(void* to, const void* from, char* error,                 \
                                         ::std::size_t error_size) noexcept {                     \
        return ::optimaru::detail::run_move_library(error, error_size, [to, from] {               \
            optimaru_move_library_body(*static_cast<::optimaru::LibraryMoves<SolutionType>*>(to), \
                                       *static_cast<const SolutionType*>(from));                  \
        });                                                                                       \
    }                                                                                             \
    static void optimaru_move_library_runtime(::std::uintptr_t* addresses) {                      \
        OPTIMARU_MOVE_LIBRARY_RUNTIME(addresses);                                                 \
    }                                                                                             \
    extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT const ::optimaru::MoveLibrary*                        \
    optimaru_move_library() {                                                                     \
        static constexpr ::optimaru::MoveLibrarySizes sizes = ::optimaru::move_library_sizes();   \
        static constexpr ::optimaru::MoveLibrarySolutionSizes solution_sizes =                    \
                ::optimaru::move_library_solution_sizes<SolutionType>();                          \
        static const ::std::string& solution = *new ::std::string(                                \
                ::optimaru::detail::readable_type(typeid(SolutionType).name()));                  \
        static const ::optimaru::MoveLibrary library = {::optimaru::kMoveLibraryMagic,            \
                                                        ::optimaru::kMoveLibraryVersion,          \
                                                        OPTIMARU_MOVE_LIBRARY_BUILD,              \
                                                        __FILE__,                                 \
                                                        solution.c_str(),                         \
                                                        typeid(SolutionType).name(),              \
                                                        sizes,                                    \
                                                        solution_sizes,                           \
                                                        &optimaru_move_library_runtime,           \
                                                        &optimaru_move_library_add};              \
        return &library;                                                                          \
    }                                                                                             \
    static void optimaru_move_library_body(                                                       \
            [[maybe_unused]] ::optimaru::LibraryMoves<SolutionType>& MovesName,                   \
            [[maybe_unused]] const SolutionType& SolutionName)

#endif  // OPTIMARU_MOVE_CUSTOM_MOVE_LIBRARY_HPP
