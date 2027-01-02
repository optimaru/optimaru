# Moved headers

The old paths have no forwarding headers: an extension written for an earlier version changes its includes.

## After 0.22.0

| Before | Now |
| --- | --- |
| `ba/move/custom/kempe_chain.hpp`, `sls/move/custom/kempe_chain.hpp`, `st/move/custom/kempe_chain.hpp` | `kempe_chain_move.hpp` in the same folder |
| `bp/move/custom/moves.hpp` | `bp/move/custom/empty_bin_move.hpp`, `repack_move.hpp`, `trade_move.hpp` |
| `bs/move/custom/open_set_move.hpp` | `bs/move/custom/open_set.hpp` |
| `cl/move/custom/empty_container.hpp`, `repack_pair.hpp`, `stop_order.hpp`, `switch_container.hpp` | `empty_container_move.hpp`, `repack_pair_move.hpp`, `stop_order_move.hpp`, `switch_container_move.hpp` in the same folder |
| `es/move/custom/window_swap.hpp` | `es/move/custom/employee_window_swap_move.hpp`, and `penalized_employees.hpp` for its getters |
| `fab/move/custom/priority_swap.hpp` | `fab/move/custom/priority_swap_move.hpp` |
| `ks/move/custom/moves.hpp` | `ks/move/custom/core_repack_move.hpp` |
| `pjs/move/custom/moves.hpp` | `pjs/move/custom/serial_schedule_move.hpp` |
| `st/move/custom/reassign.hpp`, `smart_class_swap.hpp`, `unassign.hpp` | `reassign_move.hpp`, `smart_class_swap_move.hpp`, `unassign_move.hpp` in the same folder |
| `vrp/score/constraint/late_curve_cost.hpp` | `vrp/score/constraint/late_curve.hpp` |
| `vrp/score/constraint/route_geometry.hpp`, `pdp/score/constraint/route_geometry.hpp` | `optimaru/score/constraint/geo.hpp` |
| `optimaru/python/solver_config.hpp` | `optimaru/python/config_binding.hpp` |

## 0.20.0

0.20.0 renamed folders. File names are the same, and include guards follow the new paths.

In a use case:

| Before | Now |
| --- | --- |
| `<ns>/constraints/` (and its subfolders) | `<ns>/score/constraint/` |
| `<ns>/score/` | `<ns>/score/calculation/` |
| `<ns>/search/moves/` | `<ns>/move/custom/` |
| `<ns>/search/ruin/` | `<ns>/move/strategies/ruin_recreate/ruin/` |

In the engine, under `optimaru/`:

| Before | Now | Files |
| --- | --- | --- |
| `insert/` | `construct/` | `placement.hpp` |
| `insert/` | `analysis/` | `placement_analysis.hpp` |
| `insert/` | `move/strategies/ruin_recreate/recreate/` | `repair.hpp`, `repair_pool.hpp` |
| `score/` | `score/constraint/` | `constraint_assembly.hpp`, `constraint_metadata.hpp`, `context_global.hpp`, `cost_shaping.hpp`, `disruption_cost.hpp`, `fairness.hpp`, `global_constraint.hpp`, `group_placement.hpp`, `member_change_global_constraint.hpp`, `occupancy_grid.hpp`, `preview_pieces.hpp`, `run_rows.hpp`, `shared_constraint_context.hpp`, `unit_constraint.hpp` |
| `score/` | `score/calculation/` | `decomposed_objective.hpp`, `objective.hpp` |
| `search/` | `move/custom/` | `move_extension.hpp`, `operators.hpp` |
| `search/move_mix/` | `move/small/` | `move_draw.hpp`, `move_mix.hpp` |
| `search/` | `move/` | `move_table.hpp` |
| `search/moves/` | `move/small/` | `change.hpp`, `cross_exchange.hpp`, `element_swap.hpp`, `kempe_chain.hpp`, `list_move.hpp`, `movable_entity.hpp`, `or_opt.hpp`, `relocate.hpp`, `swap.hpp`, `two_opt.hpp`, `two_opt_star.hpp` |
| `search/perturbation/` | `perturbation/` | `stagnation_kick.hpp` |
| `search/ruin/` | `move/strategies/ruin_recreate/ruin/` | `count.hpp`, `pool.hpp`, `random.hpp`, `related.hpp`, `removal_gain.hpp`, `route.hpp`, `sisr.hpp`, `worst.hpp` |
| `search/strategies/` | `move/strategies/` | `descent.hpp`, `ejection_chain.hpp`, `granular_local_search.hpp`, `iterated_local_search.hpp`, `route_elimination.hpp`, `strategies.hpp` |
| `search/strategies/` | `move/strategies/ruin_recreate/` | `paired_ruin_recreate_move.hpp`, `ruin_recreate_move.hpp`, `ruin_recreate_step.hpp` |
