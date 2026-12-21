// The forwarding headers at the engine's old header paths (AGENTS.md: a moved header
// keeps one for a release when code outside this repository includes it or
// docs/extending.md names it). Nothing in the repository includes them any more, so
// this test does: each must still compile. tests/test_layout.py checks that each one
// only forwards, and that this file includes every one.

#include "optimaru/insert/placement.hpp"
#include "optimaru/insert/placement_analysis.hpp"
#include "optimaru/insert/repair.hpp"
#include "optimaru/insert/repair_pool.hpp"
#include "optimaru/search/move_table.hpp"
#include "optimaru/search/strategies/ruin_recreate_step.hpp"
#include "optimaru/search/strategies/paired_ruin_recreate_move.hpp"
#include "optimaru/search/ruin/sisr.hpp"
#include "optimaru/search/operators.hpp"
#include "optimaru/search/move_extension.hpp"
#include "optimaru/search/moves/kempe_chain.hpp"
#include "optimaru/search/move_mix/move_mix.hpp"
#include "optimaru/search/move_mix/move_draw.hpp"
#include "optimaru/score/unit_constraint.hpp"
#include "optimaru/score/global_constraint.hpp"
#include "optimaru/score/member_change_global_constraint.hpp"
#include "optimaru/score/constraint_assembly.hpp"
#include "optimaru/score/constraint_metadata.hpp"
#include "optimaru/score/shared_constraint_context.hpp"
#include "optimaru/score/context_global.hpp"
#include "optimaru/score/group_placement.hpp"
#include "optimaru/score/occupancy_grid.hpp"
#include "optimaru/score/run_rows.hpp"
#include "optimaru/score/fairness.hpp"
#include "optimaru/score/preview_pieces.hpp"
#include "optimaru/score/objective.hpp"
#include "optimaru/score/decomposed_objective.hpp"
#include "optimaru/score/cost_shaping.hpp"
#include "optimaru/score/disruption_cost.hpp"

int main() { return 0; }
