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

// A build's own moves (docs/build-extensions.md, "A build's own moves"). A build adds moves to a
// use case without changing an engine file: it implements MoveExtension for the solution type and
// registers it with register_move_extension. Every Solver<Solution> hands itself to every
// registered extension once, just before its first solve. Nothing is registered in this repository.
//
// What an extension adds joins the use case's own moves, ruins and repairs. It reads the build's
// run settings from engine.settings().run.extension; the use case's own Config fields do not reach
// it.

template <typename Solution>
class MoveExtension {
public:
    using SolutionType = Solution;
    virtual ~MoveExtension() = default;
    // Adds this extension's moves to `engine`, which is about to solve `solution` (possibly
    // unassigned, read-only here). Called once per engine, on the thread that runs its solve; the
    // starts of a multi-start run call it at the same time, so it must not write to shared state. A
    // move may keep a reference to `solution`. If this throws, the solve throws and the engine must
    // not be used again.
    virtual void add_moves(Solver<Solution>& engine, const Solution& solution) = 0;
};

// The extensions registered for one solution type, in registration order. Registration happens at
// load time, before any solve; solves only read the list.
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

// Registers Extension (default-constructible, derived from MoveExtension<Solution>) at load time:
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
