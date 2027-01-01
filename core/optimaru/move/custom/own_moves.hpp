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
// A move that reads other settings has a static `from(config)` that makes it; the others are
// default-constructed.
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

template <typename Move, typename Config, typename = void>
struct MadeFromConfig : std::false_type {};
template <typename Move, typename Config>
struct MadeFromConfig<Move, Config,
                      std::void_t<decltype(Move::from(std::declval<const Config&>()))>>
    : std::true_type {};

}  // namespace detail

template <typename Move, typename Config>
std::unique_ptr<Move> make_own_move(const Config& config) {
    if constexpr (detail::MadeFromConfig<Move, Config>::value) {
        return Move::from(config);
    } else {
        return std::make_unique<Move>();
    }
}

// Registers the moves that are on in `config.own_moves`, in the order of the list.
template <typename Engine, typename Config>
void add_own_moves(Engine& engine, const Config& config) {
    decltype(config.own_moves)::List::for_each([&](auto tag) {
        using Move = typename decltype(tag)::type;
        if (config.own_moves.template on<Move>())
            engine.add_move_operator(make_own_move<Move>(config));
    });
}

}  // namespace optimaru

#endif  // OPTIMARU_MOVE_CUSTOM_OWN_MOVES_HPP
