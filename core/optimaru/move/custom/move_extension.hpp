// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_MOVE_EXTENSION_HPP
#define OPTIMARU_MOVE_CUSTOM_MOVE_EXTENSION_HPP

#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace optimaru {

template <typename Solution>
class Solver;

// ---------------------------------------------------------------------------
// A build's own moves (docs/build-extensions.md, "A build's own moves")
// ---------------------------------------------------------------------------
// A build of the engine adds moves of its own to a use case's search without
// changing an engine file: it implements MoveExtension for the use case's
// solution type and registers it with register_move_extension. Every
// Solver<Solution> then hands itself to every registered extension once,
// just before its first solve (Solver::solve), whichever path of the use case
// built it: every start of a multi-start run, a warm start, a solve with the
// caller's objective. With nothing registered, which is the case in this
// repository, the engine searches exactly as it would without this header.
//
// What an extension registers through the engine (add_move_operator,
// add_ruin_recreate_move, add_ruin_operator, add_repair_operator) joins the
// use case's own: moves and paired ruin-and-recreate moves are entries of
// the step's move table, ruins and repairs join the pools
// every ruin and recreate draws from; the build's run settings reach it in
// engine.settings().run.extension (settings.hpp, "Extension point"); the
// use case's own Config fields do not reach an extension.

template <typename Solution>
class MoveExtension {
public:
    using SolutionType = Solution;
    virtual ~MoveExtension() = default;
    // Adds this extension's moves to `engine`, which is about to solve
    // `solution` (its start: possibly unassigned, read-only here). Called once
    // per engine, on the thread that runs that engine's solve; the starts of a
    // multi-start run call it on their own engines at the same time, so it
    // must not write to state the starts share. An engine solves the solution
    // it was set up for, so a move may keep a reference to `solution` (its
    // problem data) for the engine's life. If add_moves throws, the solve
    // throws, and that engine is not to be used again.
    virtual void add_moves(Solver<Solution>& engine, const Solution& solution) = 0;
};

// The extensions registered for one solution type, in registration order.
// Registration happens while the program or the extension module loads
// (register_move_extension), before any solve; solves only read the list.
template <typename Solution>
class MoveExtensions {
public:
    static void add(std::unique_ptr<MoveExtension<Solution>> extension) {
        list().push_back(std::move(extension));
    }
    static bool empty() { return list().empty(); }
    static void add_moves(Solver<Solution>& engine, const Solution& solution) {
        for (const auto& extension : list()) extension->add_moves(engine, solution);
    }
    // For tests: forget every registration. Not thread-safe: never during a solve.
    static void clear() { list().clear(); }

private:
    static std::vector<std::unique_ptr<MoveExtension<Solution>>>& list() {
        static std::vector<std::unique_ptr<MoveExtension<Solution>>> extensions;
        return extensions;
    }
};

// Registers Extension (default-constructible, derived from
// MoveExtension<Solution>) and returns true, so that a build's header can
// register at load time with one line:
//
//   inline const bool registered = optimaru::register_move_extension<MyMoves>();
template <typename Extension>
bool register_move_extension() {
    using Solution = typename Extension::SolutionType;
    static_assert(std::is_base_of_v<MoveExtension<Solution>, Extension>,
                  "a move extension derives from optimaru::MoveExtension<Solution>");
    MoveExtensions<Solution>::add(std::make_unique<Extension>());
    return true;
}

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_MOVE_EXTENSION_HPP
