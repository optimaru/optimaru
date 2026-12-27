#ifndef SLS_MOVE_CUSTOM_KEMPE_CHAIN_HPP
#define SLS_MOVE_CUSTOM_KEMPE_CHAIN_HPP

#include <vector>

#include "sls/model/domain.hpp"
#include "optimaru/move/small/kempe_chain.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"

namespace sls {

// Two matches clash in a round when they share a team. A full round has no
// room for a match on its own: to move one from round a to round b, the
// matches of its two teams in b have to come to a, which pushes out two more,
// and so on around the round. A change or a swap breaks a round on the way; the
// Kempe chain (core/optimaru/move/small/kempe_chain.hpp) trades the whole ring at once
// and keeps both rounds complete.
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

using KempeChainMove = optimaru::KempeChainMove<LeagueSchedule, SharedTeam>;

}  // namespace sls

#endif  // SLS_MOVE_CUSTOM_KEMPE_CHAIN_HPP
