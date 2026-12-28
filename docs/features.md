# Features

What the engine offers to every use case, in Python and in C++.

- **Two solution shapes**: assignment (each entity takes a value) and sequence (ordered lists of
  elements), declared with `SolutionTraits<Solution>`.
- **Constraint plugins**: each constraint is a component `<Subject>Cost` with a default weight and
  level, and a caller sets `weight`, `level`, `exponent`, `offset` and `clip` per solve
  ([the contract](use-cases/README.md#constraints-names-and-knobs)).
- **Incremental scoring**: a step re-costs only what its move changed. `ScoreChecks::Full` compares
  every incremental score with a full recompute and throws `ScoreMismatchError` on a difference.
- **Explanations**: the cost of each constraint (`constraint_costs()`), of each placed item
  (`explain_placements()`), and the best places for an item (`recommend_placements()`).
- **Replanning with few changes**: `DisruptionCost` charges what moved away from a reference plan.
  Every use case has it, off by default, and reports the changes with `disruption()`.
- **Construction**: first fit, first fit decreasing, cheapest insertion.
- **Moves**: change, swap, relocate, 2-opt, Or-opt, 2-opt\*, CROSS-exchange, descent, ejection chain,
  iterated local search, route elimination, and adaptive ruin and recreate (random, related, worst,
  SISR and route ruins with regret-k repair). Each step draws one from a single weighted table, and
  `NeighborSettings::distance` biases moves toward near neighbours.
- **Acceptors**: hill climbing, late acceptance, entity tabu, simulated annealing, great deluge, step
  counting hill climbing, record-to-record travel.
- **Limits**: wall time, stall time, steps, stall steps, target score. The first one reached ends the
  solve; `request_stop()` ends it from another thread.
- **Parallel starts**: `solve_multistart()` runs independent starts and keeps the best.
- **Your own parts**: moves, ruins, repairs, acceptors, constructions and constraints plug in without
  a change to the engine ([Extending](extending.md)), and a move also into an installed optimaru
  ([Moves of your own in C++](move-libraries.md)).
