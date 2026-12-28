#ifndef SLS_CONSTRAINTS_HPP
#define SLS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "sls/score/constraint/away_to_away_hop_cost.hpp"
#include "sls/score/constraint/away_to_end_hop_cost.hpp"
#include "sls/score/constraint/away_to_home_hop_cost.hpp"
#include "sls/score/constraint/common.hpp"
#include "sls/score/constraint/consecutive_away_matches_cost.hpp"
#include "sls/score/constraint/consecutive_home_matches_cost.hpp"
#include "sls/score/constraint/home_to_away_hop_cost.hpp"
#include "sls/score/constraint/repeat_match_on_next_day_cost.hpp"
#include "sls/score/constraint/start_to_away_hop_cost.hpp"
#include "sls/score/constraint/team_conflict_cost.hpp"
#include "sls/score/constraint/workday_classic_matches_cost.hpp"

namespace sls {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("awayToAwayHopCost", 2)
//         .drop("awayToEndHopCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<TeamConflictCost>();
    assembly.emplace<ConsecutiveHomeMatchesCost>();
    assembly.emplace<ConsecutiveAwayMatchesCost>();
    assembly.emplace<RepeatMatchOnNextDayCost>();
    assembly.emplace<StartToAwayHopCost>();
    assembly.emplace<HomeToAwayHopCost>();
    assembly.emplace<AwayToAwayHopCost>();
    assembly.emplace<AwayToHomeHopCost>();
    assembly.emplace<AwayToEndHopCost>();
    assembly.emplace<WorkdayClassicMatchesCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace sls

#endif  // SLS_CONSTRAINTS_HPP
