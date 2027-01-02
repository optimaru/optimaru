// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_MOVE_CUSTOM_OWN_MOVES_HPP
#define OPTIMARU_MOVE_CUSTOM_OWN_MOVES_HPP

#include <array>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

#include "optimaru/utils/type_list.hpp"

namespace optimaru {

// The moves of a use case, each with a switch in its Config. A move declares its own:
//
//   static constexpr const char* kSetting = "separate";  // config.custom_moves.separate
//   static constexpr bool kDefaultOn = false;
//   static constexpr const char* kDescription = "...";   // for the Python stub
//
// A move that needs more has a static `from(context)` that makes it, or returns null where it has
// nothing to do; the others are default-constructed. The context is what the use case's solver
// hands to add_own_moves(): its Config, or a struct that also holds the problem and what the solver
// built for the moves. `kWeight` is the move's relative weight in the step's move table, 1 when
// left out.
template <typename Moves>
class OwnMoves;

template <typename... Moves>
class OwnMoves<TypeList<Moves...>> {
public:
    using List = TypeList<Moves...>;

    // Whether the move is on. Writable: config.own_moves.on<TradeMove>() = false.
    template <typename Move>
    bool& on() {
        return on_[index<Move>()];
    }
    template <typename Move>
    bool on() const {
        return on_[index<Move>()];
    }

private:
    template <typename Move>
    static constexpr std::size_t index() {
        static_assert(List::template index_of<Move>() < List::kSize, "not a move of this use case");
        return List::template index_of<Move>();
    }

    std::array<bool, List::kSize> on_{Moves::kDefaultOn...};
};

namespace detail {

template <typename Move, typename Context, typename = void>
struct MadeFromContext : std::false_type {};
template <typename Move, typename Context>
struct MadeFromContext<Move, Context,
                       std::void_t<decltype(Move::from(std::declval<const Context&>()))>>
    : std::true_type {};

// One `from` that is no template. A template takes every context, and overloads are not seen here.
template <typename Move, typename = void>
struct HasPlainFrom : std::false_type {};
template <typename Move>
struct HasPlainFrom<Move, std::void_t<decltype(&Move::from)>> : std::true_type {};

template <typename Move, typename = void>
struct OwnMoveWeight {
    static constexpr double value = 1.0;
};
template <typename Move>
struct OwnMoveWeight<Move, std::void_t<decltype(Move::kWeight)>> {
    static constexpr double value = Move::kWeight;
    static_assert(value > 0, "kWeight must be above 0; kDefaultOn = false turns a move off");
};

}  // namespace detail

template <typename Move, typename Context>
std::unique_ptr<Move> make_own_move(const Context& context) {
    if constexpr (detail::MadeFromContext<Move, Context>::value) {
        return Move::from(context);
    } else {
        static_assert(
                !detail::HasPlainFrom<Move>::value,
                "from() does not take a const reference to the context of this use case's solver");
        return std::make_unique<Move>();
    }
}

// Registers the moves that are on in `config.own_moves`, in the order of the list.
template <typename Engine, typename Config, typename Context>
void add_own_moves(Engine& engine, const Config& config, const Context& context) {
    decltype(config.own_moves)::List::for_each([&](auto tag) {
        using Move = typename decltype(tag)::type;
        if (!config.own_moves.template on<Move>()) return;
        if (auto move = make_own_move<Move>(context))
            engine.add_move_operator(std::move(move), detail::OwnMoveWeight<Move>::value);
    });
}
template <typename Engine, typename Config>
void add_own_moves(Engine& engine, const Config& config) {
    add_own_moves(engine, config, config);
}

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_OWN_MOVES_HPP
