#ifndef SLS_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP
#define SLS_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP

#include <memory>
#include <vector>

#include "sls/model/domain.hpp"
#include "optimaru/move/small/kempe_chain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace sls {

// Two matches clash in a round when they share a team. A full round has no room for one more match:
// to move one from round a to round b, the matches of its two teams in b must come to a, which
// pushes out two more, and so on. The Kempe chain (core/optimaru/move/small/kempe_chain.hpp) trades
// the whole ring at once, so both rounds stay complete.
struct SharedTeam : optimaru::KempeRelation<LeagueSchedule> {
    const optimaru::DecomposedObjective<LeagueSchedule>* calculator;

    explicit SharedTeam(const optimaru::DecomposedObjective<LeagueSchedule>& objective)
        : calculator(&objective) {}

    void neighbours(const LeagueSchedule& schedule, int entity, int round,
                    std::vector<int>& out) const {
        const Match& match = schedule.matches[entity];
        for (int other : calculator->members_of(round)) {
            const Match& there = schedule.matches[other];
            if (there.homeTeam == match.homeTeam || there.homeTeam == match.awayTeam ||
                there.awayTeam == match.homeTeam || there.awayTeam == match.awayTeam) {
                out.push_back(other);
            }
        }
    }
};

class KempeChainMove final : public optimaru::KempeChainMove<LeagueSchedule, SharedTeam> {
public:
    static constexpr const char* kSetting = "kempe_chain";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "two rounds trade a ring of matches that share teams, so every team still plays once "
            "in "
            "both.";
    // Against 1 for the small moves together. Tuned on the benchmark.
    static constexpr double kWeight = 0.1;

    template <typename Context>
    static std::unique_ptr<KempeChainMove> from(const Context& context) {
        return std::make_unique<KempeChainMove>(SharedTeam(context.calculator));
    }
    using optimaru::KempeChainMove<LeagueSchedule, SharedTeam>::KempeChainMove;
};

}  // namespace sls

#endif  // SLS_MOVE_CUSTOM_KEMPE_CHAIN_MOVE_HPP
