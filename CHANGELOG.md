# Changelog

## Unreleased

- **A move that takes clashing items apart in bin packing.** `config.custom_moves.separate = True` adds `SeparateMove`: it
  takes one item out of a bin that holds another of its colour or a conflict partner, and puts it where it clashes with
  nothing. It is off by default.
- **A new constraint or move is a new file, in every use case.** The build lists what is in `score/constraint/`,
  `move/custom/` and `_constraints/` (`scripts/catalog.py`), so the include lists, the instances in `constraints.py`, the
  bindings of the switches and the lists in the tests are gone. The constraints, settings and Python names are the same.
  `get_constraints()` and `enterprise_constraints()` list in alphabetical order. `list_constraints()` does too, with the
  constraints over the whole solution after the others, and `constraint_info()` adds those outside the default set at
  the end. Where the order of the moves or of a sum changed with it, a seeded solve can end on another solution than
  before. In C++ a move's switch is `config.own_moves.on<TradeMove>()` instead of a field like `trade_moves`, and the
  hand-written totals (`RawCosts`) are gone: `constraint_costs()` of a calculator gives the raw costs. In vehicle
  routing and pickup and delivery `ScoreCalculator::score()` is gone too: use `calculateScore()`. Renamed headers are
  in `docs/moved-headers.md`.
- **School timetabling: `custom_moves.unassign` and `custom_moves.reassign`** switch the two moves of a partial
  timetable. They are on by default, as before, and act only where `unassigned_lessons_cost` is soft or left out.
- **Vehicle routing: `acceptance.adaptive_penalty`**, off by default, lets the search pass through plans that break a hard
  constraint, at a price that keeps about half of the candidates feasible. With a longer iterated local search it took
  the mean gap from 6.85% to 3.39% on 12 Gehring & Homberger instances and from 2.45% to 1.54% on 10 X instances
  (15 seconds). "Longer iterated local search" in the guide has the settings and when to leave them out. In C++: `AcceptanceSettings::adaptive_penalty`. No default changes.
- **Vehicle routing and pickup and delivery: parallel starts share the distance and driving time matrices** of a plan. Each
  start had copies of its own, which at 15,000 locations are 3.6 GB a start, and 1.8 GB more for the nearby lists. In
  C++ the matrices of a plan are `optimaru::Shared<Matrix>`: they read like a `Matrix`, and `edit()` changes one.
  Build move libraries again for this version.
- **A stalled search is kicked again sooner.** Whether a search has stalled is now judged by the run since the last
  perturbation, not by the best solution of the solve, and the wait between two perturbations grows to at most 8 times
  `perturbation.unimproved_steps` or 1,000 steps per entity, where it was 4096 times. Small problems converge in less
  than a second and spent the rest of the time waiting. Half the perturbations start from the best solution instead of
  the current one, and where late acceptance runs in stages the next stage starts later. A seeded solve that stalls ends
  on another solution than before.
- **A perturbation of a small problem takes out up to 6 entities.** 10 to 30 % of a problem with fewer than 20 is one or
  two, too few to leave a local optimum: a max-cut of 6 nodes ended on 30 with every seed, where 36 is possible. Seeded
  solves of such problems, and of larger ones with a lower `max_ruin_fraction`, can end on another solution than before.
- **New moves, on by default.** Facility location: `custom_moves.resite_facility` opens and closes up to two facilities
  around a consumer and settles who goes where. Maintenance scheduling: `custom_moves.insert_job` puts a job on another
  date and pushes the crew's jobs in its way. Sports league scheduling, school timetabling and bed allocation:
  `custom_moves.kempe_chain` trades a chain of matches, lessons or stays between two rounds, slots or beds.
- **Tournament scheduling runs late acceptance in stages**, as eight other use cases do.
- **Semiconductor scheduling searches 1.2 to 2 times as many steps per second**, the more the larger the schedule, with
  the same steps and the same score. A decode stops where it meets the schedule before the move and copies the rest,
  and a rejected move is taken back without a decode.
- **The private module `optimaru._constraint` is three modules.** `EnterpriseConstraint`, `EnterpriseOnlyError`,
  `enterprise_constraints`, `enterprise_message` and `refuse_enterprise_picks` are in `optimaru._enterprise_constraint`;
  `Score`, `score_costs`, `shape` and `instance_keys` in `optimaru._scoring`. The public names (`optimaru.EnterpriseOnlyError`
  and what each `constraints` module offers) do not change.
- **Engine: `AcceptanceSettings::later_stage_custom_move_share` is removed.** No use case set it any more: the use case's
  moves keep one share for the whole solve. `MoveTable::Entry::share` is one number and `draw(rng)` takes no stage.
- **Engine: `DecomposedObjective::members_of(unit)`** gives a move the entities on a value or the elements of a list.
- **Two unused tables are gone from the C++ models**: `MeetingSchedule::roomChangeNeighbors` and
  `QuadraticAssignmentProblem::fixedLocationsOf`. Build move libraries again for this version.
- **Food packaging takes times with a UTC offset** (`2026-01-05T08:00Z`) and converts them, as flight crew scheduling does.
  They raised a `TypeError`.
- **A limit or a pin of 0 needs its cost too**: `fixed_station` and `max_station` in assembly line balancing,
  `maximum_age` in bed allocation, `max_partition_size` in max-cut. Constraints that left the cost out were accepted, and
  the 0 was ignored.
- **The Claude Code plugin runs optimaru 0.22.0** (plugin version 1.1.10). Nothing changes in the package.
- **Clearer Korean constraint texts.** The Korean descriptions (`description_ko`) of the constraint specs are reworded, and
  20 Korean labels (`label_ko`) change. Names, parameters, defaults and the English texts are the same.
- **A value out of range on an engine object raises `ValueError`.** Bed allocation, flight crew, maintenance, meeting and
  project job scheduling and the quickstart model of school timetabling read past their tables on a value that
  `set_assignment` or a constructor had accepted, and the process could crash. Values below -1 are refused too; they
  counted as unassigned, so use -1 for that. The models checked this already.
- **Bin packing keeps the bin numbers that mean something.** The renumbering after a search made `disruption_cost` and
  `disruption` count items that had not moved, and broke constraints on single bins (`allowed_bin_cost`,
  `bin_price_cost`). A warm start now keeps its bin numbers, so `bin_loads` can hold an emptied bin with 0; a plain solve
  still renumbers, unless that changes the score.
- **A repair offered as a construction (`portfolio.add_repair`) keeps out of the unassigned pool** that a use case names
  only in its traits, as pickup and delivery does. The engine's insertion could leave elements in it.
- **`construction.portfolio` with a time limit of 0 runs the construction**, as without a portfolio. It placed nothing.
- **A `config` of another type raises `TypeError` in every use case** and names the class it should be. Conference, flight
  crew and sports league scheduling raised `ValueError`.
- **Requests have `to_core()`**, the compiled problem to solve or score, as the problem models have. In school timetabling
  it holds the request's `initial_solution`.
- **`recommend_request` and `explain_request` take a `DisruptionCost` with a solution as its reference**, in vehicle routing
  and employee scheduling, as `solve_request` does. They raised a `TypeError`.
- **`with_initial_solution` of bin packing, knapsack and assembly line balancing** refuses an unknown or repeated id in the
  words the other use cases use: `solution has an unknown id in 'items': 'Z'`. It is a `ValueError` as before.
- **`optimaru.employee_scheduling.helpers` is gone.** `make_random_roster` is in `demo`, `list_constraints` in `constraints`,
  `summary` and `to_dataframe` in `report`. `optimaru.employee_scheduling` offers all four as before.
- **The notes of a timetable are plain sentences**, such as `block_periods is not supported and was ignored: C1-KOR`. In
  quickstart mode they now also name the teachers whose `max_periods_per_day` or `max_consecutive_periods` is ignored;
  only `max_periods_per_week` was named.
- **Project job scheduling refuses a pinned allocation without a mode** with a `ValueError`, as the other use cases refuse
  a pin without a value. It was put in the first mode without delay. SOURCE and SINK still need no mode.
- **The description of `ShiftModel.pinned`** (employee scheduling) is worded in plain sentences. It is in the JSON schema of
  a request; the field works as before.
- **C++: a header per move.** `bp/move/custom/moves.hpp`, `ks/move/custom/moves.hpp` and `pjs/move/custom/moves.hpp` are
  gone, and code that includes one takes the new path from `docs/moved-headers.md`. `OrderConsolidateMove` and
  `TeamCountMove` moved from their `solver.cpp` to `op/move/custom/order_consolidate_move.hpp` and
  `ts/move/custom/team_count_move.hpp`. Solves do not change.
- **C++: distances on the globe are in the engine.** `optimaru::haversine_meters` and
  `optimaru::smallest_enclosing_radius` (`optimaru/score/constraint/geo.hpp`) replace `detail::haversineMeters` and
  `detail::smallestEnclosingRadius` of vehicle routing and of pickup and delivery, with the same results.
- **C++: the binding of the solver settings is `optimaru/python/config_binding.hpp`.** It had the name of
  `optimaru/solver_config.hpp`. A `bindings.cpp` that calls `bind_solver_config` includes it itself;
  `constraint_binding.hpp` no longer does.
- **A solver setting has one name in Python and in the binding.** `bindings.cpp` binds it under its path,
  `"stop.time_limit_seconds"`, and the table that translated the names is gone. A flat name from before 0.8.0
  (`spent_limit_seconds`) gets the message of any unknown name instead of its new place, a wrong value in a C++ `Config`
  is refused with the Python path (`acceptance.entity_tabu_size must be >= 0`), and a group's settings are printed
  and listed by `to_dict()` in the order they are bound. A build binds its own settings the same way; `_optimaru_fields`
  is gone.
- **The stubs list every setting**, and the reference pages show every setting that all use cases share. Those are
  declared once, in `optimaru/_settings.pyi`, each with a text; `perturbation`, `run.random_seed` and others had none
  and were missing from the pages. The stubs of `optimaru.modeling` and `school_timetabling._core.canon` lacked the
  `construction` group, and the quickstart's said that `run.random_seed = 0` is a random seed: it is a seed like any
  other.
- **C++: `optimaru::SharedConfig`** holds the settings that every `Solver::Config` has whatever its score type, food
  packaging's included, which repeated them. `SolverConfigBase<Score>` adds the target score and the callback.
- **C++: helpers that only a `ScoreCalculator` calls are private**, in bed allocation, employee, sports league and
  tournament scheduling and the quickstart model of school timetabling.
- **C++: the last camelCase names of the engine are snake_case.** `unfairnessFromAggregates` is
  `unfairness_from_aggregates`, `RunRows::rowCost` is `row_cost`, and a shared context has `reset_once` and `claim_reset`
  where it had `resetOnce` and `claimReset`. Code that uses one takes the new name. The operator selectors' `reset()`,
  which nothing called, is gone.
- **Solving on the API: two small corrections.** A `Retry-After` date without a zone is read as UTC, not in the machine's
  time zone. A call with wrong arguments still raises `TypeError` before anything is sent, in Python's shorter words.
- **Maintenance scheduling: `generate_demo_data()` starts on a fixed day**, Monday 2026-01-05, and gives the same dates in
  every week. It started on the next Monday after today. In C++ `mnt::nextMonday` and `mnt::todayEpochDay` are gone.
- **Tournament scheduling: picks without both hard constraints search without `custom_moves.team_count` and
  `selection.value_recommender`.** Both read counts that only the hard constraints keep; for such picks the solver kept
  a second set of counts. Every other solve is the same.
- **School timetabling: the quickstart model no longer turns on ruin and recreate as a move by itself.**
  `strategies.ruin_recreate_weight` is 0 (off) by default, as in the main model; it was `0.2 / cells` for 900 to 1300
  cells (timeslots times rooms) and 0 elsewhere. Solves of that size change; set the weight to `0.2 / cells` to get the
  old ones back. A negative weight, which meant automatic, raises `ValueError`.
- **The MCP tools `recommend` and `explain` refuse constraints that leave out the cost of a limit** of a pickup and
  delivery request, such as `max_stops`, as `solve` does and as they do for vehicle routing.
- **Types: `solve` has one result per kind of problem** in the five use cases that solve a request. A model gives the
  solution model and a compiled plan gives that plan, where a type checker saw either of the two.
- **`optimaru.modeling` compiles more functions that look something up in a written-out set** (`x in {8, 0}`). One loaded
  from a `.pyc` file could count as changed since the import, and ran in Python.

## 0.22.0

Code of your own runs at the engine's speed. The Python cost functions of `optimaru.modeling` are compiled, and
costs and moves you write in C++ load into an installed optimaru. `parallel_solver_count` works with a constraint list
in every use case, and in 17 use cases a solve that is cut off by its limit ends on a descent, so it leaves fewer simple
improvements behind.

What to know before you upgrade: a seeded solve can end on another plan than in 0.21.0. `om.solve` calls this
machine's C++ compiler when there is one and the solve is long enough to gain by it; `compile=False` turns that off.
`full_assert` ends a solve with an error when a move breaks its contract, where 0.21.0 could return the damaged plan.

- **The Python functions of `optimaru.modeling` are compiled.** `om.solve` translates the cost functions
  and the distance of a model to C++, compiles them with this machine's compiler and has the engine call the
  copies: 27 times as many steps per second on a knapsack of 200 items and 14 times on a routing problem of 100
  visits, with the same steps and the same score. Python works out beforehand whatever depends on the data alone, so
  the data can be dicts, dates and objects of any class; numpy arrays work too. Each copy is compared with its
  function before the engine gets it and on the solution found, and is not used when it differs. A function that cannot
  be translated runs in Python, with an `om.NotCompiledWarning` at the line that stopped it. `solve(compile=)` asks for
  it (`True`) or turns it off (`False`); `om.compile_report(model)` says how each function runs. Not on Windows or
  in the musl Linux wheels, where everything runs in Python as before.
- **Costs of your own in C++ for a model.** `om.build_costs("costs.cpp", data={...})` compiles cost functions written
  with `OPTIMARU_COST` and hands them the data; `native=costs["capacity"]` on a constraint has the engine
  call one in place of its Python function, which stays the reference. `om.load_costs` takes a library built before
  or by another language's tools, and `native=` a ctypes function.
- **A model whose constraints are all compiled solves with several parallel starts** (`parallel_solver_count`), and
  without holding Python's lock.
- **`full_assert` no longer calls a correct model corrupt over a rounding residue.** Fractional
  medium costs that cancel (200.1 and -200.1) leave about 1e-14, which is 1e-5 of the soft level,
  and next to a total near 0 the check took that for a wrong score. It now allows for the size of
  the costs that were added, not only of their total. Solves are unchanged.
- **Bed allocation: a stay without a bed in the reference of `DisruptionCost` never counts**, also
  when the reference is a compiled `BedPlan`, where "no bed" is a value of its own: giving such a
  stay a bed cost 1, and leaving it without one was rewarded. References given as a model or a dict
  were read right. In the engine `SolutionTraits` may name that value (`unassigned_value`).
- **Models of your own: the penalty for what is left unassigned joins the engine's table of facts
  per entity and value** and no longer keeps a move from being previewed. The cost functions
  themselves still do: a model with one is searched as before.
- **Moves of your own in C++, loaded into an installed optimaru.** `optimaru.moves.build("my_moves.cpp")`
  compiles one C++ file with this machine's compiler, against the headers of the engine and of the use cases'
  models, which the package now ships, and
  `config.custom_moves.libraries = [...]` gives its moves a share of the steps
  (`config.custom_moves.library_share`, one step in ten by default). It works with `solve` in every use case, in
  every parallel start, and in a model of `optimaru.modeling`. `moves.load` takes a library built
  before, for a machine without a compiler, and `moves.compile_flags` serves a build system of your own. Linux and
  macOS; not Windows or the musl Linux wheels. A library built from other headers, or for another C++ standard
  library, is refused with the difference named; so is a solve on the optimaru API with one, since the code is on
  this machine. A C++ program puts libraries into `CustomMoveSettings::libraries`
  (`move/custom/move_library.hpp`). Without a library every seeded solve is what it was. The guide is
  [Moves of your own in C++](https://github.com/optimaru/optimaru/blob/main/docs/move-libraries.md).
- **`full_assert` checks what a move promises, not only the score.** A use case's, a build's or a library's move that
  leaves an entity without a value or an element out of every list, moves a pinned entity, changes the solution
  before it returns `false`, does not undo exactly, makes another move than the one it priced, writes to the solution
  without the editor, or proposes an index out of range now ends the solve with the move's name and what it did
  (`move/custom/contract_check.hpp`). So does a repair of the caller's that does not put back all it got. Before, the
  score agreed with the recompute and the solve returned the damaged plan, or crashed later. The `Score corruption`
  error names the move as well when it shows in a step of one. A move that leaves entities out on purpose declares it:
  `MoveOperator::may_unassign()`. A move library is checked in every solve, without `full_assert` too: all of it in
  the first steps of each move, and in every step what it proposes and every index it writes. C++ code compiled with
  `OPTIMARU_CHECK_WRITES` has the check of every write as well.
- **A move on lists can be `propose()` alone.** `optimaru::ListBatchMove` (`move/custom/list_batch_move.hpp`) is
  what `BatchMove` is for entities: the move names the lists that change and what each holds afterwards, and the
  engine writes, scores and undoes it.
- **School timetabling: a fixed block is the course's block, wherever it is in the week.**
  `fixed_slots` were pinned to a course's lessons in time order and the block was always the last
  `block_periods` of them. A three-period course with a double period fixed on Monday and its
  single one on Wednesday was therefore infeasible, and so was one with the double period fixed and
  the third period free. A run of fixed slots as long as the block is now pinned to the block's
  lessons, and the other fixed slots to the other lessons. This matters most when a timetable is
  solved again with every lesson fixed except a few: one such course made the whole timetable
  infeasible. Fixed slots that leave no room for the block still end INFEASIBLE, and `notes` now
  names the course. A problem without fixed slots in a course that has a block is compiled and
  solved as before.
- **The Claude Code plugin runs optimaru 0.21.0** (plugin version 1.1.9). Nothing changes in the package.
- **`parallel_solver_count` works with a constraint list.** A solve with `constraints=[...]` ran one
  start in every use case but vehicle routing and pickup and delivery, whatever the count said.
  Now each start scores on its own copy of the picks, as there, and the best one is returned. One
  start is the same solve as before, but for the two use cases of the next entry. Employee
  scheduling's `solve(constraints=...)` still runs one start on a `DecomposedCalculator` you built
  yourself, which keeps the state of one search. The picks can be a generator with several starts
  too, now in vehicle routing and pickup and delivery as well, where the second start found it used
  up, and so can a parameter of a pick, such as `worker_indices` or a disruption's `reference`. Employee scheduling's `Solver` and the one of school timetabling have
  the `solve_with_constraints(problem, constraints)` of the other use cases now. In C++
  `optimaru/python/constraint_binding.hpp` has the helpers a binding uses (`solve_with_constraints`,
  and its halves `calculators_for` and `solve_starts`), and `Solver::solve(problem, calculator)` stays
  one start.
- **A time limit that comes early leaves fewer simple improvements behind.** Late acceptance takes
  longer to converge the larger the problem is, and a solve cut off before that returned a plan that
  single moves could still improve. In 17 use cases the search now goes back to its best plan when a
  tenth of the time or step limit is left, and takes nothing worse from there but a kick when it stalls
  (`AcceptanceSettings::closing_descent` in C++, 0 = off, which a solver of your own keeps). A solve
  with an `acceptance.late_acceptance_size` of its own searches as before, and so do the routing use
  cases, employee scheduling, school timetabling, bin packing, box sizing and semiconductor
  scheduling. A seeded solve that ends on its limit returns another plan than 0.21.0.
- **Conference scheduling and food packaging search the same way with and without a list.** With one,
  conference scheduling ran its time limit as one search instead of `acceptance.restart_segments`
  restarts and left `selection.hot_talk_probability` out, and food packaging never moved a line to
  another operator. Where a food packaging solve runs several searches one after the other
  (`run.operator_rounds`), its parallel starts all go on from the best plan after each of them, with
  a list as without one.
- **Food packaging places the jobs when there is no time to search.** With `time_limit_seconds=0` it
  returned the plan it was given, every other job on no line. It now returns the constructed plan, as
  the other use cases do. A limit above 0 that is over before the search starts (a solve that waited
  for its turn) cuts the construction short instead: the jobs are all placed, without a search for a
  good place.
- **Food packaging searches the whole time limit at once where lines share operators.** It split the
  limit into five searches, with the operators reassigned between them (`run.operator_rounds` = 0,
  automatic). On plants of 60 to 700 jobs one search ended better in 41 of 45 pairs of solves of 3,
  10 and 30 seconds, with less than half the late and unassigned minutes. The operators are
  reassigned after it. A solve that goes on from a plan you gave still splits the limit in five,
  which did as well or better there. Two things change for a solve you compare with 0.21.0: a step
  limit counts for each search, so a solve from scratch that ends on `stop.step_limit` takes a fifth
  of the steps it took, and the searches after the first draw other random numbers for the same seed,
  so `operator_rounds=5` brings back the five searches but not the same plan.
- **An element taken from a compiled problem before a solve stays valid with several starts.** After
  `shift = schedule.shifts[0]` and a solve with `parallel_solver_count` above 1, `shift` referred to
  freed memory in the use cases with moves of their own. It now reads the solution, as after one
  start.
- **`enclosing_circle_radius_cost` no longer stalls the search.** In vehicle routing and pickup and
  delivery the circle was built in route order, so the radius of the same stops differed by up to
  1e-7 m from one order to another, and the local search took reordering a route for a gain. On some
  plans one search step went on doing so for more than ten seconds: a plan of 32 visits and 400 steps
  that took 14 s of CPU now takes 0.2 s. The radius of the same stops is now the same number in every
  order, and the local search asks for an improvement above rounding noise (1e-9, or a relative 1e-14
  for large scores) in every use case that visits elements in a sequence. A seeded solve can end on
  another plan than in 0.21.0.
- **One seed takes the same path on more platforms.** The worst ruin (`WorstRuin`) sorted its
  candidates by gain alone, and in which order equal gains came was up to the C++ standard library,
  so a seeded, step-limited solve could end on another plan on Linux than on macOS. Equal gains now
  keep the candidates' order. A seeded solve in which gains tie can end on another plan than in
  0.21.0. Where the last bit of a floating-point number decides, platforms can still differ.
- **Employee scheduling: `worker_pairing_cost` with one worker as both `anchor` and `paired`.** The
  search followed that worker's changes on one side only, so the score it kept drifted from the real
  one.
- **Every field of the problem and result models of vehicle routing, employee scheduling, school
  timetabling, meeting scheduling and knapsack says what it means**: its unit, what 0 or None
  stands for, and which fields no solve reads. The parameters of employee scheduling's
  constraints are still to come. The texts are in the models' JSON schemas, so an editor, the MCP
  server and the API document show them. Nothing else about the models changes.

## 0.21.0

`solve()` takes the pydantic problem in every use case. Vehicle routing and pickup and delivery say
what kept a visit or a request out of the plan (`unassigned_reasons`). Employee scheduling searches
faster on large rosters and with constraints scoped to some shifts, and with
`custom_moves.employee_unassign` on and `unassigned_shifts_cost` soft it can leave a shift empty
instead of breaking a hard rule when there are too few people.

Some problems that were solved before are refused now, with a `ValueError` that names the list and
the id: two items of one list with the same id in a problem of any use case, two employees of one
name in an `EmployeeSchedule` built by hand, two teams of one name in a tournament, and a repeated
subject, teacher, class group, room or course id in school timetabling's quickstart mode. The result
of such a problem could not tell the two apart. No Python name and no field of a request or a result
is removed or renamed.

- **`solve()` takes the pydantic problem in every use case.** In vehicle routing, pickup and
  delivery, order picking, employee scheduling and school timetabling `solve()` took the compiled
  problem only and a model had to be wrapped in a request for `solve_request()`. It now also
  takes the problem model (`RoutingInput`, `PdpInput`, `SchedulingInput`, `TimetableProblemModel`;
  in order picking the `OrderPickingRequest`, which holds the problem) and returns the response
  model, as `solve_request()` does for the request its keywords describe. `config` travels as
  the settings that differ from the defaults; `on_new_best` is refused for a model. With an
  optimaru API key set, a model passed to `solve()` is solved on the API. A compiled problem is
  solved in place as before. In school timetabling changed `config.cost.weights` travel as the
  request's `weights`.
- **Vehicle routing and pickup and delivery refuse ids used twice.** A compiled plan with two
  vehicles of one id solved without complaint, and `routes()`, a map by vehicle id, then held
  one route for the two: the other route's visits were in no route of the result. Two vehicles
  or two visits (two vehicles, two requests or two stops in pickup and delivery) with one id
  now raise `ValueError` on every solve and score, as the models already did; a
  `VehicleRoutePlan` or a `PdpRoutePlan` with such ids is refused when it is made.
- **Every use case refuses ids used twice.** The same check now runs on the compiled problems of the
  sixteen use cases that still took two items of one list with one id (two shifts, two rooms, two
  lessons, two teams, ...) and returned a result in which two items shared it: assembly line
  balancing, bed allocation, conference scheduling, employee scheduling, facility location, flight
  crew scheduling, food packaging, maintenance scheduling, meeting scheduling, order picking,
  project job scheduling, quadratic assignment, school timetabling, sports league scheduling, task
  assigning and tournament scheduling (team assignment ids, and teams by their name). A solve or a
  score of such a problem raises `ValueError` naming the list and the id; project job scheduling,
  task assigning and order picking refuse it when the compiled problem is made. `solve()` of a
  pydantic model with such ids (two rooms of a conference, two crews, two teams, ...) raises the
  same error where 0.20.0 solved it. Two conference talks with one `code` are refused the same way.
  A compiled employee is identified by its `name` (the models pass the worker's id there): an
  `EmployeeSchedule` built by hand with two employees of one name solved before and is now refused,
  so give each a name of its own. School timetabling's quickstart mode refuses a repeated subject,
  teacher, class group, room or course id with the canonical mode's message; it used to take such
  input, teaching a repeated course twice and counting a repeated room as two rooms.
- **`unassigned_reasons(plan)`** in vehicle routing and pickup and delivery: per unassigned
  visit or request, the hard and medium constraints that get worse at its best place
  (`{"C7": ["vehicle_capacity_cost"]}` for a demand no vehicle carries), read from
  `explain_placements`. A solve that leaves something out still raises nothing; this is the
  short way to ask why. It reads a compiled plan; for a pydantic model it raises `TypeError`,
  which says how to build the plan.
- **Employee scheduling: too few people for the shifts no longer breaks the hard rules** when
  `custom_moves.employee_unassign` is on and `unassigned_shifts_cost` is soft. The search never
  emptied the last assigned shift of a day and location, so a shift for one person was always
  filled, even when only a hard violation could fill it. While somebody has a hard violation, one
  unassign step in twenty now empties a shift of such an employee, the last one of its group
  included. Nothing changes with the option off, or while nobody has a hard violation.
- **Employee scheduling searches faster with constraints scoped to some shifts and on large
  rosters.** A constraint with `shift_indices` priced every move by counting the employee's whole
  row again; it now keeps the delta of the constraint it scopes. A build's own constraint whose
  `delta_cost()` looks at the employee's other shifts must read them through `members` alone: a
  shift scope now asks that delta, with the shifts in scope as `members`, where 0.20.0 recomputed
  `cost()`. `assignment_cost`, scoped or not, joins the engine's table of facts per shift and
  employee and its move previews. A seeded solve with `assignment_cost` on some shifts can end on
  another solution than in 0.20.0. The list of nearby shifts, built at the start of a solve, no
  longer compares every pair of shifts, so a long roster no longer starts its search late, which
  could overrun a short time limit. In the engine a use case whose nearby distance is the
  difference of two numbers sets `settings.selection.nearby.position` for the same lists.
- **Employee scheduling: a worker named twice in `worker_indices` counts once.** The search added
  up such a worker's changes twice, so the score it kept drifted from the real one and it could end
  on a worse roster. In the engine a constraint's `scoped_units()` list is read as a set.
- **The README opens with the model-based quick start and with changing the rules**: picking,
  weighting and re-levelling constraints, an objective swapped for another, a constraint used
  twice.
- **Employee scheduling constraints can describe their rule for a worker's row**
  (`DescribesRow`, `es/score/constraint/row_rules.hpp`): the runs, gaps, totals and patterns a custom
  move needs to build a row day by day. The constraints about consecutive days, weekly hours and
  rest days, rest after a run, day and location counts, target days off and day patterns describe
  themselves. Solves are unchanged.
- **A build's own run settings reach food packaging too** (docs/build-extensions.md, "A build's own run
  settings and search hooks"). Its `Config` was the only one without them, so a build could add
  moves to its search but not a setting that turns them on. Nothing changes in the package.
- **The Claude Code plugin runs optimaru 0.20.0** (plugin version 1.1.8). Nothing changes in the package.

## 0.20.0

Every use case has one scoring path: a solve without constraints runs on the same constraint
assembly as a solve that picks them, and the hand-written incremental calculators are gone. The
engine prices a move before making it for more kinds of constraint, so the assembly runs at about
the speed of the calculators it replaces, and faster wherever constraints are picked. In vehicle
routing `solve(plan)` without constraints now prices every vehicle limit, and in pickup and
delivery a compiled plan is scored on every limit it sets. The folders of the engine and of the
use cases follow the steps of a solve: an extension that includes engine headers changes its
includes as `docs/moved-headers.md` lists. No Python name and no field of a request
or a result is removed or renamed. A seeded run can end on another solution than in 0.19.1.

In vehicle routing the iterated local search re-examines only the visits next to a change by
default, which shortens the gap to the best known on the Gehring & Homberger and CVRPLIB X sets.

- **School timetabling has one scoring path.** `solve(table)` without constraints now scores on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator
  (`CanonicalIncrementalScoreCalculator`,
  `st/score/calculation/canonical_incremental_calculator.hpp`) is gone. `ScoreCalculator` stays as
  the full recompute the assembly is checked against, and gives `calculate_score` and the final
  score. The constraints about classes, teachers and rooms read one shared context,
  `st::canon::Occupancy`, and every constraint prices a change or a swap before it is made. The
  default solve makes other choices than before, so a seeded run ends on another timetable: at
  2 million steps on schools of 6, 15, 30 and 60 classes and 130 seeds it is better on 253 runs,
  worse on 264 and equal on 3, with the same average score on every size, at 0.96 to 1.08 times the
  old calculator's steps per second. While hard violations are left the steps are slower: the first
  400,000 on 30 and 60 classes take 1.3 to 1.4 times the CPU time (0.13 s against 0.10 s), so a
  solve that is cut off that early does not gain: in the same CPU time it is better on 27 runs and
  worse on 33. **A solve with picks is much better:** it takes twice the steps per second on 6
  classes, and on 30 and 60 classes 1 million steps end better on all 32 runs, without a hard
  violation on 28 of them where the old search left some on all 32; the old search is still behind
  on 30 of the 32 when it gets more CPU time.
  Partial timetabling (`unassigned_lessons_cost` on soft) places more: on 30 classes with one day
  taken out, 2 million steps leave the penalty at 29% of what it was. A soft constraint without a
  field in `ObjectiveWeights` is scored at its default weight, no longer left out. For components of
  your own: `slot/slot_constraint.hpp` (`GroupableSlotConstraint`), `slot/slot_delta_group.hpp`,
  `teacher/teacher_mask_hub.hpp` (`TeacherMaskHub`, `TeacherDayMaskConstraint`),
  `detail::OwnerDayMasks` and `move/custom/hot_source.hpp` are gone; derive from
  `SlotLoadConstraint` or `OccupancyMetricConstraint` (`occupancy.hpp`) instead. The extending
  guide is measured again: step 5 adds the term to the full recompute only.
- **The quickstart model of school timetabling scores on constraints too.** Its calculator
  (`SchoolTimetablingIncrementalScoreCalculator`, `st/score/calculation/incremental_calculator.hpp`)
  is gone, and with it the last calculator written for one use case. Its seven constraints
  (`st/constraints.hpp`) read one shared context, `LessonPairs`. The search makes the
  same moves, so a seeded run of a given length ends on the same timetable; it takes 1.1
  times the steps per second on the S and M schools of track 1 and 0.98 times on L.
- **A shared context can price a preview for all its globals at once** (assignment shape).
  `SharedConstraintContext::preview_moves()` works out the totals as they will be after the moves,
  and a global names its own as `RawSource::previewed`; with whole weights a preview is then one
  call and one integer sum.
- **A constraint can name who breaks it** (`core/optimaru/score/constraint/violation_source.hpp`,
  assignment shape). A constraint that returns a `ViolationSource` from `violation_source()` tells
  guided moves which places are violated and which entity is behind each;
  `DecomposedObjective::violating_entity(rng)` draws from those of every hard constraint, and
  `names_violations()` says whether there is one.
- **A `BatchMove` can compare several proposals.** `candidates()` says how many times `propose()` is
  called in a step; the best scored is the move. Without it a step draws one, as before.
- **A preview on the assignment shape has a number too**: `SharedConstraintContext::preview_pass` is
  set while the constraints price a change or a batch, so a context can work an answer out once for
  all of them.
- **Pickup and delivery has one scoring path.** `solve(plan)` without constraints now scores on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator
  (`PdpIncrementalScoreCalculator`, `pdp/score/calculation/incremental_calculator.hpp`) is
  gone. **This changes what a compiled plan is scored on:** `Solver.solve(plan)`, `pdp.solve(plan)`
  and `calculate_score(plan)` used to score seven constraints and leave out the vehicle limits, load
  targets, fixed costs, pinned stops and required vehicles of the plan, unless it had a request
  group or a profile request list. They score all of them now. `solve_request` always did, so its
  results differ only by the speed. A plan that sets none of these scores as before. The components
  read one shared context, `pdp::detail::RouteWalks`, price a move before it is made, and are not
  asked on a vehicle whose limit is not set. Against the old calculator the assembly takes 0.96 to
  1.01 times the steps per second on four sizes, on the same scores at the same step count; on the
  20 benchmark instances and three seeds the default solve is better on 1 run, worse on 1 and equal
  on 58 at 2 seconds, and equal on all 60 at 10 seconds. A plan with vehicle limits, which was
  scored on the assembly before, takes 1.9 to 2.7 times the steps per second: better on 16 runs,
  worse on none and equal on 44 at 2 seconds, and 10, 0 and 50 at 10 seconds. For components of your
  own: `requestCost()` of a `RequestCouplingConstraint` is asked for places a request does not have
  yet (a move preview), so read its arguments and not the plan's routes. The extending guide is
  measured again: step 5 adds the term to the full recompute only.
- **Order picking has one scoring path.** `solve(solution)` without constraints now searches on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator is
  gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and gives
  `calculate_score` and the final score). The four constraints read one shared context,
  `op::detail::TrolleyLoads`, and price a move before it is made, so the assembly takes 1.16 to 2.57
  times the steps per second of the old calculator on five sizes, on the same scores at the same
  step count. On the 20 benchmark instances and three seeds the default solve is better on 3 runs,
  worse on none and equal on 57 at 2 seconds, and equal on all 60 at 10 seconds. The whole-order
  move (`custom_moves.order_consolidate`) reads the same context, so a solve with picks now has it
  too, unless none of the four built-in constraints is picked. For components of your own: a move
  preview asks `cost()` for a list the solution does not hold yet, so read the `members` it is
  given. The extending guide is measured again: step 5 adds the term to the full recompute only.
- **Two helpers for shared contexts of the sequence shape**
  (`core/optimaru/score/constraint/preview_slots.hpp`): `PreviewSlots<T>` keeps what a context worked
  out for the lists of one move preview, so that every component that asks gets the same walk, and
  `for_each_piece_change()` calls back for the runs that leave a list or join it, for a cost that does
  not read the order.
- **Food packaging has one scoring path.** `solve(schedule)` without constraints now searches on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator is gone
  (`ScoreCalculator` stays as the full recompute the assembly is checked against, and gives
  `calculate_score` and the final score). The five constraints read one shared walk of a line,
  `fp::detail::LineTimes`, and price a move before it is made, so the assembly takes 1.25 to 1.56
  times the steps per second of the old calculator on seven sizes, with and without shared operators,
  on the same scores at the same step count. On the 20 benchmark instances and three seeds the default
  solve is better on 19 runs, worse on 6 and equal on 35 at 2 seconds, and 14, 16 and 30 at 10
  seconds. For components of your own: `detail::jobsOfUnit()` is gone, and `detail::walkChain()` takes
  the `members` that `cost()` is given (a move preview asks for a list the schedule does not hold
  yet). `detail::cleaningWindows()` and `detail::sameOperatorLines()` are gone too; `LineTimes` has
  both. The extending guide is measured again: step 5 adds the term to the full recompute only.
- **Project job scheduling has one scoring path.** `solve(schedule)` without constraints now searches
  on the default constraint assembly, as a solve with picks does, and its own incremental calculator
  is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and gives
  `calculate_score` and the final score). The four constraints read one shared context,
  `pjs::ScheduleDates`, which follows a change through the jobs it really shifts, in precedence order.
  The assembly takes 0.97 times the steps per second of the old calculator on the demo instance and
  1.00 to 1.06 times on four larger sizes, on the same scores at the same step count. On the 20
  benchmark instances and four seeds the default solve is better on 2 runs, worse on none and equal on
  78 at 2 seconds, and equal on all 80 at 10 seconds. In the engine, an assembly without unit
  constraints no longer saves and folds units it has nothing to ask about. For components of your own:
  `ScheduleAggregateConstraint` has no `needsDates` argument any more. The extending guide is measured
  again: step 5 adds the term to the full recompute only.
- **Facility location has one scoring path, and the engine prices several changes before making
  them.** `solve(problem)` without constraints now searches on the default constraint assembly, as a
  solve with picks does, and its own incremental calculator is gone (`ScoreCalculator` stays as the
  full recompute the assembly is checked against, and gives `calculate_score` and the final score).
  At the same step count the scores are the same. The assembly is slower than the old calculator on
  small instances (0.82 times the steps per second on the smallest measured) and faster on large
  ones (1.16 times), part of it because the moves that open and close facilities take their census in
  one pass. On the 20 benchmark instances and four seeds the default solve is better on 6 runs,
  worse on 6 and equal on 68 at 2 seconds, and 9, 9 and 62 at 10 seconds. The extending guide is
  measured again: step 5 adds the term to the full recompute only.
- **Bed allocation has one scoring path, and costs that are facts share one table.** `solve(plan)`
  without constraints now searches on the default constraint assembly, as a solve with picks does,
  and its own incremental calculator is gone (`ScoreCalculator` stays as the full recompute). A unit
  constraint whose cost is a sum of one term per member, a fact of the problem, says so with
  `sums_member_facts()`: the engine looks every term up once per solve and adds the weighted terms of
  all such constraints into one table, so ten of bed allocation's twelve constraints cost a move two
  reads together. The assembly took about a quarter of the old calculator's steps per second before;
  it now takes about 0.9 times those of 0.19.1 (0.88 to 0.92 on the `medium` and `xlarge` benchmark
  instances, both built with one compiler), on the same scores at the same step count. On the 20 benchmark instances and four seeds the default solve
  is better on 19 runs, worse on 10 and equal on 51 at 2 seconds, and 13, 17 and 50 at 10 seconds, no
  difference that a sign test can tell from chance (p = 0.14 and 0.58). `PerStayRoomGroup`, the delta
  group that did this for one use case, is gone. The extending guide is measured again: step 5 adds
  the term to the full recompute only.
- **New engine pieces for the assignment shape.** `Objective::preview_batch()` prices a swap or a
  move of many entities without writing it, when every constraint opts in with
  `supports_batch_preview()`; an assembly that does not writes and undoes as before.
  `optimaru::BatchMove` is a custom move that writes only `propose()`, the entities and their new
  values: the engine scores, writes and undoes it. `optimaru::UnitLoads` and
  `optimaru::LoadConstraint` keep a load per unit (demand per facility, weight per bin), so a cost of
  the load is one function, `load_cost()`. `cost_is_constant_time()` lets a constraint be asked once
  per unit at the end of a batch. A rejected move that was written puts the saved costs back and asks
  no unit constraint again. For moves of a build's own: `fl::FacilityPlan` hands its changes to
  `propose()`; `commit()`, `undo()`, `touchedAny()` and `committedAny()` are gone, and the engine's
  `apply_swap()` is `draw_swap()`, which no longer writes.
- **Meeting scheduling has one scoring path.** `solve(schedule)` without constraints now searches
  on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives `calculate_score` and the final score). Every constraint prices a change
  before it is made, and the attendance context keeps where each meeting sits in flat arrays, so
  the assembly takes 1.08 to 1.74 times the steps per second of the old calculator on five sizes,
  on the same scores at the same step count. On the 20 benchmark instances (two seeds) the
  default solve is better on 13 runs, worse on none and equal on 27 at 2 seconds, and 3, 1 and 36
  at 10 seconds. The extending guide is measured again: step 5 adds the term to the full
  recompute only.
- **Sports league scheduling has one scoring path.** `solve(schedule)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives `calculate_score` and the final score). The round-index pair constraints read
  one shared context, `RoundBuckets`, and every constraint prices a change before it is made, so
  the assembly takes 1.07 to 1.18 times the steps per second of the old calculator on four of five
  league sizes and 0.91 times on the smallest (6 teams), on the same scores at the same step count.
  On the 20 benchmark instances (two seeds) the default solve is better on 11 runs, worse on 8 and
  equal on 21 at 2 seconds, and 18, 12 and 10 at 10 seconds. A solve with picks now also moves the
  costliest of a few drawn matches (`costliest_match_sample`), priced by the caller's own soft
  constraints: with the default picks it ends where the default solve does, at 3.2 million steps per
  second on the demo league, up from 1.3. `RunRows::preview_move()` prices a member's move within a
  row before it is made. The extending guide is measured again: step 5 adds the term to the full
  recompute only.
- **Maintenance scheduling has one scoring path, and the engine prices a change before making
  it.** `solve(schedule)` without constraints now searches on the default constraint assembly, as
  a solve with picks does, and its own incremental calculator is gone (`ScoreCalculator` stays as
  the full recompute the assembly is checked against, and gives `calculate_score` and the final
  score). On the assignment shape the engine now asks the objective for the score of a changed
  value (`Objective::preview_change()`) and writes the change only when the search keeps it, or
  when a constraint at a non-zero weight cannot say. Unit constraints with a `delta_cost()`, delta
  groups and globals opt in with `supports_change_preview()`; one that does not keeps working
  as it is. A solve with maintenance picks takes 5.7
  million steps per second on the `large` instance, up from 3.8. The old default calculator took
  about 1.2 times the steps per second of the assembly, and the two searches now visit different
  schedules for one seed, so they were compared over seeds: on the 20 benchmark instances and ten
  seeds the default solve after the change is better on 90 runs, worse on 85 and equal on 25 at 2
  seconds, and 81, 95 and 24 at 10 seconds, no difference that a sign test can tell from chance
  (p = 0.76 and 0.33). A use case whose constraints do not answer previews searches as before,
  move for move. The extending guide is measured again: step 5 adds the term to the full
  recompute only.
- **Task assigning has one scoring path.** `solve(solution)` without constraints now searches on
  the default constraint assembly, as a solve with picks does, and its own incremental calculator
  is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and
  gives `calculate_score` and the final score). The five constraints that sum along an
  employee's chain read one shared context, `detail::TaskChains`, which walks a candidate list
  once per preview for all of them, and `unassignedTasksCost` answers previews, so the assembly
  previews its moves. A step on the demo takes 608 cycles, down from 2,333 on the assembly and
  634 on the old calculator, on the same scores; on the 20 benchmark instances the default
  solve ties the old one or beats it at 10 s (19 ties, 1 better) and ties it on all 20 at 30 s.
  The extending guide is measured again: step 5 now sets a default weight and adds the term to
  the full recompute.
- **Employee scheduling has one scoring path.** `solve(schedule)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own
  incremental calculator, with its pair cache, is gone (`ScoreCalculator` stays as the full
  recompute the assembly is checked against, and gives `calculate_score` and the final score).
  The old calculator took about 1.6 times the steps per second of the assembly (4.58 against
  2.89 million at the medium size), but both reach the same score at the same step count, and
  `solve(schedule)` before and after ends on the same score on 17 to 20 of the 20 benchmark
  rosters (with the default constraints) at 2, 10 and 30 seconds, and within 1.5 soft points
  either way on the others. The delta group's path without its table of shift pairs, which
  large rosters take, has a test of its own. The extending guide is measured again: step 5 adds
  the term to the full recompute only.
- **Knapsack has one scoring path.** `solve(problem)` without constraints now searches on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator
  is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and
  gives `calculate_score` and the final score). The old calculator took about twice the steps
  per second (2.21 against 1.03 million on n500), but on the 20 benchmark instances the default
  solve before and after ends on the same value at 10 and 30 seconds, and on 19 of 20 at 2
  seconds (one value lower by 1 of 34,532); on plain instances of 5,000 and 20,000 items both
  reach the same value at 2 and 10 seconds. The extending guide is measured again: step 5 adds
  the term to the full recompute only.
- **Box sizing has one scoring path.** `solve(problem)` without constraints now searches on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator
  is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and
  gives the final score). The old calculator took about twice the steps per second (1.80
  million against 0.88 on the demo instance, 237 against 127 thousand on 1,000 parcel sizes,
  24 against 16 thousand on 8,000), on the same scores at the same step count, and on the 20
  benchmark instances the default solve before and after ends on the same result at 2 seconds
  (two seeds) and 30 seconds. A default solve under `full_assert` with fractional box costs next to very large
  voids can now report rounding, as a solve with picks already could. The extending guide is
  measured again: step 5 adds the term to the full recompute only.
- **Bin packing has one scoring path.** `solve(problem)` without constraints now searches on
  the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives `calculate_score` and the final score). The old calculator took about 2.5
  times the steps per second where a step is a change or a swap, and about 1.1 times in the
  default search, whose macro moves take most of a step. The default solve before and after
  uses the same number of bins on 22 generated instances (two seeds, 2, 10 and 30 seconds),
  and on 159 of Falkenauer's 160 instances at 1 and at 5 seconds; the other one, a triplet
  instance of 501 items (not the same at the two budgets), took one bin more, and the 20
  instances of that class tie at 5 and 10 seconds on three other seeds. The comparisons of raw totals in the
  tests read one list of constraint names. The extending guide is measured again: step 3 adds
  the raw total to the full recompute, and step 5 weighs it.
- **Quadratic assignment has one scoring path.** `solve(problem)` without constraints now searches
  on the default constraint assembly, as a solve with picks does, and its own incremental calculator
  is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and gives
  `calculate_score` and the final score). On its own the switch cost speed: in an earlier session
  the old calculator took about 1.26 times the steps per second. The flow cost now takes a facility
  that moves from one location to another in one pass over the others (`on_member_moved`, below)
  instead of one for the leave and one for the join, and the default solve runs at 4.23 million
  steps per second against the old calculator's 3.86 on the 40-facility instance of the extending
  guide (both measured in one session, in CPU time on a busy machine), on the same search and the
  same final score; on QAPLIB's tai50a, 5 million steps take 1.20 seconds against 1.47. Before that
  change, on QAPLIB's 33 instances of 30 to 50 facilities, two seeds each, the default solve before
  and after ended on the same cost in 64 of 66 runs at 2 seconds, 65 at 10 seconds and all 66 at 30
  seconds; the others were 0.17 to 0.66 percent higher. The C++ tests compare the assembly's raw
  totals with the full recompute's through one list of constraint names. The extending guide is
  measured again: step 3 adds the raw total to the full recompute, and step 5 weighs it.
- **Assembly line balancing has one scoring path.** `solve(line)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own
  incremental calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is
  checked against, and gives `calculate_score` and the final score). The old calculator took
  about 1.7 times the steps per second (3.68 against 2.11 million on the 100-task line of the
  benchmark, in CPU time on a busy machine), on the same search and the same final score. The
  default solve before and after uses the same number of stations on 27 instances of the public
  archive's large class at 2 and 10 seconds and 11 of its very large class at 10 and 30 seconds.
  The random walk of `alb_test` now compares every raw total of the assembly with the full
  recompute after each move. The extending guide is measured again: step 3 adds the raw total
  to the full recompute only, and step 5 weighs it.
- **Max-cut has one scoring path.** `solve(problem)` without constraints now searches on the
  default constraint assembly, as a solve with picks does, and its own incremental calculator is
  gone (`ScoreCalculator` stays as the full recompute the assembly is checked against, and gives
  `calculate_score` and the final score). Two changes made the assembly as fast as the old
  calculator: `partitionSizeBoundsCost` has an exact delta, so no constraint of the default
  assembly is re-costed from scratch and the engine stops copying the touched sides before every
  move it tries, and the cut is kept in one walk of the vertex's edges per flip instead of two
  (below). On the same steps the default solve ends on the same score as before, at about the same
  speed (6.87 against 6.84 million steps per second on g400 of the benchmark, in CPU time on a
  busy machine). At a fixed time, on 30 random graphs of 200 to 3,000 vertices (plain, with fixed
  vertices, with same- and different-side pairs, with size bounds, with exact sizes, and all of
  them together), two seeds each, the default solve before and after ends on the same cut in 35 of
  60 runs at 2 seconds, 46 at 10 seconds and 49 at 30 seconds; it is better in 23, 12 and 9 (by up
  to 2.1 percent at 2 seconds, on the largest graphs) and worse in 2, 2 and 2 (by up to 0.77
  percent). The comparisons of unit costs in the C++ tests read one list of constraint names, and
  the random walk of `mc_test` now compares every unit cost of the assembly with the full
  recompute after each move. The extending guide is measured again: step 3 adds the raw costs to
  the full recompute, step 4 says why every constraint that scores should have a delta, and step 5
  weighs the costs.
- **Semiconductor scheduling has one scoring path.** `solve(problem)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked against,
  and gives the final score). The schedule evaluator now keeps its totals until the next change, so
  the twenty components that read it decode and re-cost once per score, not twenty times. On the
  same steps the default solve ends on the same score as before on all 17 instances measured (the
  benchmark's lots12 to lots48 with their extra seeds, lots72 and lots96, and the web demo), at a
  median of 1.00 times the old speed (0.96 on the 32-row web demo, 1.02 to 1.06 on 96 lots). At a
  fixed time, two seeds each, the default solve before and after is better in 13 and worse in 14 of
  34 runs at 2 seconds, and better in 19 and worse in 13 at 10 seconds; a run of the old solver
  against itself at 2 seconds gives 18 and 10, so these are the spread of time-limited runs, not a
  change in the search. The C++ random walk of `fab_test` now compares every raw total of the
  default assembly with the full recompute after each move. The extending guide is measured again
  for one scoring path.
- **Conference scheduling has one scoring path.** `solve(schedule)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives the final score). The 37 components name their member of the shared tallies'
  `Breakdown` in the constructor instead of overriding `select()`, and the hot-talk hint reads the
  tallies through `shared_context()`. On the same steps the default solve ends on the same score as
  before on all 17 instances measured (the demo and generated conferences of two to eight days), at
  a median of 0.93 times the old speed (0.87 on the 15-talk demo, 0.94 to 0.97 on six and eight
  days). At a fixed time, two seeds each, the default solve before and after is better in 11 and
  worse in 13 of 34 runs at 2 seconds, and better in 10 and worse in 10 at 10 seconds, the median
  gap 0 at both; the old calculator, a step about 7% cheaper, is no longer worth a second scoring
  path. `cs_test`'s random walk now runs on the default assembly and checks the hot-talk view too.
  The extending guide is measured again for one scoring path.
- **Tournament scheduling has one scoring path.** `solve(schedule)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives the final score). The two hard constraints read one shared context,
  `TeamDays`, which keeps how many slots each team holds on each day, so a slot joining a team
  costs one lookup; `TeamCountMove` reads its counts off that context too, and
  `confrontationCountImbalanceCost` updates its pair counts in one walk over the day when a slot
  moves between teams. On the `xlarge` instance, 1 million steps, the default solve runs at 0.56
  million steps per second against 0.48 on the old calculator (3.60 against 3.18 with
  `custom_moves.team_count` off), on the same scores. At a fixed time, two seeds on the 20
  benchmark instances, the default solve before and after ties in 38 of 40 runs at 2 seconds and
  is better in 2, and ties in 37 and is better in 3 at 10 seconds; it is worse in none. The
  extending guide is measured again for one scoring path.
- **Flight crew scheduling has one scoring path.** `solve(schedule)` without constraints now
  searches on the default constraint assembly, as a solve with picks does, and its own incremental
  calculator is gone (`ScoreCalculator` stays as the full recompute the assembly is checked
  against, and gives `calculate_score` and the final score). The four constraints about an
  itinerary read one shared context, `Itineraries`, which walks a changed itinerary once for all
  four and not at all when a move is undone, and a delta group prices the six together. A solve
  with the six picked runs at 4.20 million steps per second on the guide's instance, up from
  1.40. The default solve runs at the old calculator's speed there (4.05 million); on the
  benchmark instances it runs from about three quarters of it on the smallest to 1.1 times on
  the largest, on the same scores. At a fixed time, two seeds on the 20 benchmark instances, the
  default solve before and after ties in 34 of 40 runs at 2 seconds, is better in 4 and worse in
  2, and ties in 36 at 10 seconds, better in 2 and worse in 2. A soft cost without shaping now
  takes a shorter path into the total on every move, in every use case, with the same
  arithmetic. The extending guide is measured again for one scoring path.
- **A global constraint can hand the objective its total.** `GlobalConstraint::raw_source()`
  returns the address of an `int64` total that the global's context keeps current, and its sign;
  the objective reads such totals at each score without calling the globals, recomputes a
  contribution only when its total moved, and sums the score in integers when every source is
  unshaped with a small whole weight, on the same score bit for bit. Globals without a source
  are asked as before, next to the sources.
  `DecomposedObjective::shared_context<Context>()` returns the context of a key, so a solver can
  read it outside the score. Both have engine tests.
- **A move between two units reaches a global constraint as one call.** On the assignment shape,
  an entity that moves from one unit to another used to reach each `MemberChangeGlobalConstraint`
  as a leave and then a join. It now comes as `on_member_moved(solution, entity, from_unit,
  from_members, to_unit, to_members)`, made once both units' members are updated; the default
  makes the same two `on_member_changed` calls, so a global that does not override it scores as
  before. One whose update for the two is one pass overrides it: max-cut's cut weight walks a
  flipped vertex's edges once.
- **One unfairness measure in the engine.** Employee scheduling and tournament scheduling each
  kept a copy of the load-balance measure (the root of the summed squared deviations, rounded to
  six significant figures). The copy is now `optimaru::unfairnessFromAggregates` and
  `optimaru::unfairness` in `score/fairness.hpp`, which new constraints can use too; the two use
  cases' `ScoreCalculator` functions forward to it, so their scores do not change.
- **Project job scheduling derives the dates once per score.** The three constraints of the
  assembly that read the date chain each derived it for themselves; they now read one shared
  context, `ScheduleDates`, which hears every change and derives the chain at most once per
  score. The assembly runs 1.73 million steps per second on the demo, up from 1.42, and 0.65 on
  the benchmark's `medium` instance, up from 0.54, on the same scores (main and this change
  measured side by side). The extending guide is measured again, in a session of its own.
- **Runs of consecutive positions in the engine.** `optimaru::RunRows` (`score/run_rows.hpp`)
  keeps member counts per (row, position) and, when a position turns occupied or empty, reprices
  only the run through it with the caller's cost of one run. Sports league scheduling's
  consecutive home and away constraints used to re-score the whole team row on every change; both
  its assembly and its own calculator now use `RunRows`. A step of the assembly takes 2,322 cycles
  on the demo, down from 2,901, and the default path 1,379, down from 1,444 (same steps, same
  scores).
- **Meeting scheduling walks the attendance arcs once per move.** The four attendance
  constraints of the assembly (required and preferred attendance conflicts, both together, room
  changes) each walked the moved meeting's attendee arcs; they now read one shared context,
  `AttendanceArcs`, which computes all four terms in one walk. A step of the twelve-constraint
  assembly takes about a fifth fewer cycles (2,869 to 2,315 on the demo, same steps, same
  scores), and the extending guide, measured again in a session of its own, reads 1.95 million
  steps per second where it read 1.51. A pick of only one of the four, `roomChangeCost` alone for
  example, now computes all four terms on every move: a little more per step than before, still
  less than the default assembly. `AttendanceArcConstraint` stays for constraints you write.
- **One base for globals that read a shared context.** `optimaru::ContextGlobalConstraint<Solution,
  Context>` and `optimaru::ResetOnceContext` (`score/context_global.hpp`) create, bind and reset
  a shared context once per calculator reset and send its globals no change; a subclass writes
  only `cost()`. `optimaru::shared_context_as<Context>()` binds one from a unit constraint. Bed
  allocation's night counts, conference scheduling's tallies, school timetabling's teacher masks
  and semiconductor scheduling's schedule view use it in place of their own copies of that
  wiring, with the same scores and speed.
- **Food packaging's cleaning-conflict constraint reprices only the lines a move changed.**
  `operator_cleaning_conflict_cost` on the constraint assembly keeps each line's cleaning
  windows and the overlap of each pair of lines that share an operator, and after a move
  recomputes only the changed lines' windows and pairs instead of every pair of jobs. The
  monolithic calculator reads the same helpers (`detail::cleaningWindows`,
  `detail::windowOverlap`). The assembly takes a seventh of the cycles per step it took, and runs
  1.7 million steps per second on the demo plant and 1.3 million on 300 jobs and 10 lines, on
  the same scores. The extending guide is measured again.
- **One occupancy grid for the scheduling pair rules.** `optimaru::OccupancyGrid`
  (`score/occupancy_grid.hpp`) counts the members over each (resource, time cell) and returns the
  pairs a member makes or breaks when it joins or leaves. Bed allocation's night counts and
  maintenance scheduling's crew and tag day overlaps keep their counts there. Meeting
  scheduling's `room_conflict_cost`, `meeting_overlap_cost` and `consecutive_meetings_cost` read
  one shared context of grain counts. A move no longer compares the moved meeting with every
  other meeting, so the meeting assembly runs 1.51 million steps per second on the demo, up from
  0.96, on the same scores.
- **Bed allocation's constraint assembly takes about half the time per step.** The per-stay
  rules that read the room are read from one table built when a solve starts, and the two
  pair rules (`bed_conflict_cost`, `mixed_gender_room_cost`) read per-night occupancy counts
  kept once for both, so a move no longer walks the other stays of a bed or room. The demo
  instance runs 3.1 million steps per second on the assembly, up from 1.7, on the same scores.
- **Faster previews on the constraint assembly.** A candidate route is summed up once per move
  preview, in the same pass that times it, and the context those sums live in prices every
  built-in term of the route in one call (`SharedConstraintContext::bind_preview_terms` and
  `preview_unit`, new optional hooks of the engine's decomposed objective; a global can read a
  unit's term as its part, `GlobalConstraint::preview_part_term`, and a global that costs nothing
  until the next reset is left out of the previews, `GlobalConstraint::costs_nothing`). The
  weights stay the components' own and every preview still equals the applied score under
  `ScoreChecks::Full`.
- **Lateness curves.** `LateCurveCost` (C++, `vrp/constraints/late_curve_cost.hpp`) sums a
  function of each visit's late minutes over a route: their squares, an exponential, a charge
  per late visit. Up to four curves are previewed from the timing pass of the candidate route,
  as the late minutes are; more, or a plan the timing pass does not cover, walk the route.
- **One scoring path for vehicle routing.** `vrp.solve(plan)`, `Solver(config).solve(plan)` and
  the C++ `Solver::solve(plan)` without constraints solve on the default constraint assembly (the
  set `get_constraints()` lists), every parallel start on its own; `calculate_score` scores on it
  too, and `solve_request` without constraints always takes `Solver.solve`. The monolithic
  incremental calculator, the C++ `needsConstraintAssembly` and the routing between the two paths
  are gone; `ScoreCalculator::score` stays as the tests' reference recompute of the four core
  constraints and `vehicle_max_end_time_cost`. What a caller can notice: `solve(plan)` and
  `calculate_score` now score `max_end_time`, `max_stops`, `max_travel_time`,
  `max_route_duration`, `min_load_ratio`, `fixed_cost` and `max_route_radius_meters`, which they
  left out before (`solve_request` already scored them); a plan that sets none of them scores as
  before, and seeded searches take other paths. Cycles per step of the default solve (100,000
  steps, one thread, Apple M4 Max) against 0.19.1, where these instances went to the assembly
  because their vehicles end the day at the depot's closing time: R101 49.5k against 244k, C101
  56.0k against 256k, R1_10_1 179k against 1,157k, RC2_10_1 294k against 2,315k.
- **Route measures on the shared route sums.** A per-vehicle constraint whose cost is a function
  of the route's totals (its visits, load, service, driving or end time) registers it with
  `RouteSumsContext::addMeasure` (C++, `vrp/constraints/route_sums.hpp`; the base
  `MeasuredUnitConstraint` does the wiring) and is priced in the same call as the built-in
  terms of a candidate route. `max_stops_cost`, `max_travel_time_cost`,
  `max_route_duration_cost`, `route_duration_cost` and `vehicle_fixed_cost` are measures now,
  where a vehicle with the limit had its candidate routes written out: with a `max_stops` on
  every vehicle, R101 takes 59k cycles per step where it took 75k (30,000 steps), R1_10_1 259k
  where it took 340k. A measure is taken only when some vehicle sets its limit, five at most
  per plan; past that, or when a measure declines (a fixed cost with a fraction, a `max_stops`
  on a plan with reload stops), the constraint answers as before.
- **Moves into an empty vehicle try one vehicle of each kind.** The granular local search and
  the repair tried every empty vehicle for every visit; on a fleet of identical vehicles where
  few are used (Gehring & Homberger: 250 vehicles, 20 to 90 used) that was most of their
  previews. Two vehicles that differ in nothing but their id and route
  (`SolutionTraits::lists_alike`, a new optional traits hook) now count as one kind, and one
  empty vehicle of each kind is tried, while the objective scores such vehicles alike
  (`Objective::alike_lists_score_alike`). Every built-in constraint does; a constraint written
  for particular vehicles (a table keyed by vehicle) keeps `tells_alike_lists_apart()` at its
  default, true, and the moves then try every empty vehicle as before. The regret repair
  ranks a visit's places among these candidates, so on such a fleet its regret no longer counts
  the same empty vehicle k times and the order it inserts visits in changes. 15-second solves of
  the public engine (seed 0) run 33% more steps on R1_10_1 and 45% more on RC2_10_1.
- **Per-vehicle limits leave the vehicles without the limit out of their scope.**
  `max_route_duration`, `max_route_radius_meters`, `max_stops`, `max_travel_time`,
  `min_load_ratio` and `fixed_cost` cost nothing on a vehicle that does not set them, so the
  constraint assembly no longer asks them there (`costsNothingOn`); with a literal offset
  (`clip = false`) every vehicle stays in scope, as the offset formula charges each of them.
  Scores are unchanged, and `constraint_costs()` still lists every vehicle as `units`
  (`UnitConstraint::reported_units`).
- **Faster previews on the vehicle-routing constraint assembly.** `vehicle_max_end_time_cost`
  leaves the vehicles without a `max_end_time` out of its scope, and `visit_order_cost`,
  `backhaul_order_cost`, `profile_forbidden_visit_cost` and `profile_preferred_visit_cost`
  leave every vehicle out on a plan without visit orders, rear-loaded backhauls or profile visit
  lists; `profile_forbidden_visit_cost` also leaves out each vehicle whose profile entry forbids
  nothing. The shared route sums answer `max_end_time_cost` and `travel_time_cost` from one walk
  of the candidate route. Same scores and same seeded searches; the assembly's steps per second
  (100,000 steps, every default constraint) rise by 9 to 11% on Solomon, 9 to 12% on Gehring &
  Homberger and 27 to 43% on CVRPLIB X-n289-k60 and X-n895-k37.
- **`iterated_local_search_near`**, on by default in vehicle routing: the iterated local
  search's descent re-examines only the visits a change gave a new predecessor, successor or
  route instead of every visit of a changed route. The visits that other strategies or a
  rejected iteration give new neighbours are marked the same way. Paired 30-second solves of
  the default configuration, two seeds, mean gap to the best known: Gehring & Homberger -0.57
  points on 60 instances not used to develop it, CVRPLIB Set X -0.28, Solomon unchanged. Seeded
  solves take other paths than before. The modeling layer does not bind it until it is measured
  there.
- **Vehicle routing's hand-written incremental calculator is removed** (`incremental_calculator.hpp`
  and its two `.cpp` files): the constraint assembly scores every solve (see above).
- **Time windows in the nearby lists** (`selection.driving_time_nearby_wait_weight`,
  `selection.driving_time_nearby_late_weight`, both 0 by default): above 0, a visit's nearby
  visits are ranked by the driving time plus the weighted least wait and least lateness between
  the two (Vidal et al. 2013), so visits close on the map but at opposite ends of the day drop
  down each other's lists. Paired 30-second solves on the 60 Gehring & Homberger instances, two
  seeds, at 0.02 and 1: mean gap to the best known 1.25% against 1.41%, fewer vehicles on R2
  and RC2; the Solomon set unchanged; a plan without time windows ranks as before. On the
  default configuration the gain holds from 600 visits up (-0.36 points on held-out Gehring &
  Homberger instances, none of it below 600 visits) and Solomon comes out 0.09 points worse, so
  it stays off by default. Vehicle routing only: pickup and delivery keeps the driving time until
  it is measured there.
- **A shared context can hear each join and leave once.** On the assignment shape a
  `SharedConstraintContext` that returns `true` from `hears_member_changes()` is told every join
  and leave once (`on_member_changed(unit, entity, joined)`), before the constraints, and a global
  whose cost reads only its context returns `true` from
  `GlobalConstraint::notified_through_context()`, so the objective sends it no change itself.
  School timetabling's five teacher-mask constraints now read the calculator's one
  `TeacherMaskHub` this way (it no longer counts its subscribers to drop the repeated
  deliveries, and the teacher-mask constructors and `defaultConstraints()` take no hub), a step
  on its constraint assembly costs about 10% fewer cycles, and semiconductor scheduling's
  twenty schedule-view constraints share one notification too.
- **Conference scheduling's constraint assembly keeps its terms up move by move.** The 37
  components read `ConferenceTallies` (new, `cs/score/tallies.hpp`): every constraint's raw units
  kept up from the talk that joins or leaves a cell, from counters per timeslot, instead of a full
  recompute over every pair of talks per score. The incremental calculator folds the same tallies
  with the default weights, so the two paths share one incremental definition of each term. A
  step on the assembly costs about a third of the cycles it did on the demo conference, and on
  a five-day conference of about 180 talks the assembly is within 17% of the default path, with
  the same scores. A new constraint that projects the breakdown now adds its term to the tallies
  as well as to the full recompute (the extending guide, step 2), and turning it on by default
  takes only its weight.
- **A rejected ruin and recreate move is undone list by list.** On a sequence solution the
  move (the built-in `ruin_recreate_weight` and moves registered with
  `Solver::add_ruin_recreate_move`) put every list back and rebuilt the objective and the element
  index for the whole solution; it now restores only the lists the ruin and the recreate changed,
  through the editor's list hooks, as the iterated local search's undo does. Same moves, same
  scores; cheaper steps when the move touches a few of many lists (a registered SISR move on
  Gehring & Homberger R1_10_1: 30% more steps in 20 seconds).

Documentation site:

- **The GitHub Pages copy is indexed again.** 0.19.1 made it `noindex` so that optimaru.com's
  copy at `/engine-docs/` would be the only one; that took the docs out of the search results
  for the name before optimaru.com's copy could take their place. dev and the older releases
  stay `noindex`.
- **A sitemap at the root of the docs.** `latest/sitemap.xml` lists the newest release's pages
  under `<minor>/`, outside its own folder, which a sitemap may not do; the build also copies it
  to the root (`/engine-docs/sitemap.xml` on optimaru.com).
- **One constraint spec class per file.** Each use case's spec classes moved out of `constraints.py`
  into its private `_constraints/` package, one class per module named after it
  (`_constraints/vehicle_capacity_cost.py`), so a new constraint is a new file. Only the internal
  layout changed: `constraints.py` imports every class and keeps the instances, `_DEFAULTS`,
  `__all__`, `get_constraints()` and `score()`, so every import and attribute stays where it was.
  The classes keep `optimaru.<use case>.constraints` as their `__module__`, so pickles, `repr` and
  tracebacks name the public module.
  The extending guides say where the file goes.
- **One move class per header.** The use cases' own moves that shared a file now have a header
  each in `<ns>/search/moves/`, and their ruins one in `<ns>/search/ruin/`: bin packing's
  `EmptyBinMove`, `RepackMove` and `TradeMove` (`moves.hpp` includes the three), pickup and
  delivery's `PairRelocateMove`, `PairExchangeMove` and `PairRuin`, employee scheduling's
  `SmartChangeMove`, `UnassignMove` and `EmployeeHotRuinOperator`, facility location's
  `CloseFacilityMove`, `SwapFacilityMove` and `OpenFacilityMove` (moved out of `solver.cpp` and
  `facility_plan.hpp`), and the engine's `PairedRuinRecreateMove`
  (`search/strategies/paired_ruin_recreate_move.hpp`, with the step both destroy-repair moves
  share in `ruin_recreate_step.hpp`). Only the layout changed: seeded solves end on the same
  scores, and every header that was included before still is.
- **Large score files split by role.** `core/optimaru/score/decomposed_objective.hpp` keeps
  `ConstraintTotal` and `DecomposedObjective`; the constraint bases and their helpers moved to
  headers of their own (`unit_constraint.hpp`, `global_constraint.hpp`,
  `member_change_global_constraint.hpp`, `shared_constraint_context.hpp`,
  `constraint_metadata.hpp`, `preview_pieces.hpp`, `cost_shaping.hpp`), which it still includes.
  Container loading's `PackingCache` moved out of `cl/score/packing.cpp` into
  `packing_cache.hpp`/`.cpp`. No code changed.
- **Engine layout follows the solve.** The folders of `core/optimaru/` are now the steps of
  `docs/how-it-solves.md`: `construct/` (it also holds `placement.hpp`, the one element at its
  best place, formerly in `insert/`), `solution/`, `stop/`, `perturbation/`
  (`stagnation_kick.hpp`, formerly `search/perturbation/`), `move/`, `score/` and `accept/`.
  `move/` replaces `search/`: `move_table.hpp`; `strategies/`, with `strategies/ruin_recreate/`
  holding the destroy-repair moves, `ruin/` (formerly `search/ruin/`) and `recreate/`
  (`repair.hpp`, `repair_pool.hpp`, formerly in `insert/`); `custom/` (`operators.hpp`,
  `move_extension.hpp`); and `small/` (formerly `search/moves/`, with `move_mix.hpp` and
  `move_draw.hpp`). `select/` stays where it was. `score/` keeps the score and its levels at its
  root, `score/calculation/` holds `Objective` and `DecomposedObjective`, and `score/constraint/`
  the constraint bases, their helpers, `cost_shaping.hpp`, `disruption_cost.hpp` and the assembly.
  `placement_analysis.hpp` is `analysis/placement_analysis.hpp`. Class names and behaviour do not
  change (seeded solves end on the same scores along the same trajectories). The old paths keep no
  forwarding headers: include the new ones. By folder, `insert/placement.hpp` is
  `construct/placement.hpp`, `insert/placement_analysis.hpp` is `analysis/placement_analysis.hpp`,
  `insert/repair*.hpp` are in `move/strategies/ruin_recreate/recreate/`, `search/operators.hpp`
  and `search/move_extension.hpp` are in `move/custom/`, `search/move_table.hpp` is
  `move/move_table.hpp`, `search/move_mix/*.hpp` and `search/moves/` are `move/small/`,
  `search/ruin/` is `move/strategies/ruin_recreate/ruin/`, `search/strategies/` is
  `move/strategies/` (the ruin-and-recreate moves, `ruin_recreate_step.hpp` and
  `paired_ruin_recreate_move.hpp` in its `ruin_recreate/`), `search/perturbation/` is
  `perturbation/`, `score/objective.hpp` and `score/decomposed_objective.hpp` are in
  `score/calculation/`, and the other moved `score/*.hpp` (the constraint bases, their helpers,
  `cost_shaping.hpp`, `disruption_cost.hpp`, `constraint_assembly.hpp`, `constraint_metadata.hpp`)
  are in `score/constraint/`. `docs/moved-headers.md` lists every old and new path.
- **Use cases are laid out like the engine.** Each use case's `<ns>/` now uses the engine's
  folder names for the same roles: its constraints moved from `<ns>/constraints/` to
  `<ns>/score/constraint/`, its calculators and what only they read from `<ns>/score/` to
  `<ns>/score/calculation/`, its moves from `<ns>/search/moves/` to `<ns>/move/custom/` (every
  one is a `MoveOperator` registered with `add_move_operator`, the engine's `move/custom/` plug-in
  point) and its ruins from `<ns>/search/ruin/` to `<ns>/move/strategies/ruin_recreate/ruin/`.
  `constraints.hpp`, `solver.*`, `model/`, `construct/` and `accept/` stay where they were.
  File and class names do not change, include guards follow the paths, and seeded step-limited
  solves of all 24 use cases end on the same scores along the same trajectories. No old path
  keeps a forwarding header (nor do the engine's, above): a build that includes a use-case header
  changes its include (`docs/moved-headers.md`). `tests/test_layout.py` checks the
  new folders.

## 0.19.1

**From 0.19.0.** Documentation site only; the package and its solvers are unchanged.

- **A title and a description per page.** Each page's `<title>` is its heading, where the
  navigation names many pages alike ("Guide", "Python", "Adding a constraint"), and its meta
  description is its opening prose instead of the site's one line on every page. Pages carry
  Open Graph tags from the same title and description.
- **One indexed copy.** The pages of `dev` and of every release but the newest are `noindex`
  and have no sitemap, and the GitHub Pages copy is `noindex` as a whole
  (`build_versioned_docs.py --no-index`), since optimaru.com serves the same site at
  `/engine-docs/`.
- **Strict docs builds are strict.** `--strict` builds no longer pass `--quiet`, which hid the
  warnings they fail on; the two changelog links this caught now work on the site.

## 0.19.0

**From 0.18.6.** Vehicle routing gains backhauls: visits that collect a load on the way back, and
rear-loaded vehicles that serve them after their deliveries. A plan without them solves as before.

- **Backhaul visits** (`VisitModel.backhaul`, `Visit.backhaul`; C++ `Visit::backhaul`). A backhaul
  is a collection (a return, empty pallets, goods from a supplier): its load (`demand`, `demands`)
  is picked up at the visit and carried to the end of its trip, which is the end depot, the next
  reload stop or, on an open route, the last stop. With a backhaul in the plan the two capacity
  costs hold the peak load along the route, as with `picked_up_at`: the vehicle leaves with its
  deliveries, drops each one and takes each collection on; a reload stop unloads what was
  collected. A backhaul visit is no reload stop and has no `picked_up_at`, and no visit names it as
  its `picked_up_at`. `backhaul` acts through the capacity costs, so a request whose constraints
  leave both out is refused. The group operators' insertion scan holds the collected load on every
  leg to the end of its trip.
- **`backhauls_last` and `backhaul_order_cost`** (hard, weight 1000, in the defaults). A vehicle
  with `VehicleModel.backhauls_last` (C++ `Vehicle::backhaulsLast`) is rear-loaded: in each of its
  trips every backhaul comes after every visit that delivers a depot load (no backhaul, no reload
  stop, no `picked_up_at`, some demand above 0). The new constraint counts each (backhaul,
  delivery) pair of a trip served backhaul first; it costs nothing on a vehicle without the flag
  or on a plan without backhauls, so no existing solve changes. Pickup-and-delivery visits and
  visits with nothing to unload may go anywhere. On a rear-loaded vehicle the insertion scan puts
  a backhaul only behind the deliveries of its trip. Vehicle routing now has 22 constraints (20
  per vehicle, 2 global). The CP-SAT reference models read neither field. The optimaru API (the
  Enterprise edition) takes both fields and the constraint by name; it has to follow this release.

## 0.18.6

**From 0.18.5.** The time limit holds on large problems: it counts from the `solve()` /
`solve_request()` call, the construction stops at it, and writing the result no longer grows
with the square of the problem. With the same limit, a large problem now gets less search time
than on 0.18.5, and a construction cut short at the limit can leave hard constraints broken.
Solves that finish their construction well within the limit search as before. The release also
carries a moved development script and the plugin's move to 0.18.5 (below); the package is
unchanged by them.

- **The time limit counts from the call, and the construction stops at it.** Before, the
  clock started at the engine's search: reading the request, building the problem (travel-time
  matrices and the like) and anything a use case did before the engine were outside
  `time_limit_seconds`, and the built-in construction (portfolio `"off"`, the default) never
  looked at the clock. A large problem could run far past its limit: a 6,000-visit routing
  plan given 1 s took 16.6 s. Now `solve()` and `solve_request()` note when they were called
  (`optimaru._solve.solve_clock`), every `SolverConfig` made or copied in the call carries it
  (`Limits::started_at`, `SolverConfigBase::started_at` in C++), and the built-in
  construction and a use case's own (`Solver::set_construction`) stop scanning at the limit
  and place the rest without a scan, as they already did under a portfolio. A construction
  cut short can break hard constraints, which the search has no time left to repair: give a
  large problem the time its construction needs.
  A time limit of 0 is still the construction only, run to the end. The stages of
  employee scheduling, food packaging and conference scheduling count from the same start.
  The limits on time since the last improvement count from the start of the search, as
  before. A C++ caller that sets no `started_at` gets the old start (the engine's `solve()`)
  with the construction now cut at the limit. Step-limited solves whose construction ends
  within the time limit are unchanged, bit for bit.
- **Writing a result no longer copies a list per item.** The `solve_request()` of vehicle
  routing, pickup and delivery and order picking, and the `from_core()` of task assigning, bed
  allocation, flight crew scheduling and project job scheduling read a compiled list (such as
  `plan.visits`) inside their loops, and each read copies the whole list out of the engine, so
  writing the result grew with the square of the problem: 2.6 s after the search for a
  6,000-visit routing request. They now read each list once.
- **`publish_benchmarks.py` moved to `scripts/local/`.** `scripts/` keeps what CI and the docs build run;
  `scripts/README.md` describes every script with examples. Nothing changes in the package.
- **The Claude Code plugin runs optimaru 0.18.5** (plugin version 1.1.7). Nothing changes in the package.

## 0.18.5

**From 0.18.4.** A new extension point: a given ruin and repair registered as one move
(`Solver::add_ruin_recreate_move`). A search that registers no pair is unchanged, bit for bit. The
release also carries the plugin's move to 0.18.4 (below); the package is unchanged by it.

- **A ruin and a repair as one move.** `Solver::add_ruin_recreate_move(name, ruin, repair, size,
  weight)` registers a given `RuinOperator` and a given `RepairOperator` as one entry of the move
  table, with no move class: each draw ruins, recreates, scores and is undone from a snapshot
  when rejected. The ruin's size is `RuinSize::up_to(n)` (a count from 1 to `n`) or
  `RuinSize::mean(m)`, `m` on average with the spread left to the ruin through the new
  `RuinOperator::select_ruin_set_of_mean` (by default a count from 1 to `2m - 1`, `2m` rounded;
  `SisrRuin` draws a number of strings by its paper's rule, at most n - 1 of n). Neither
  operator joins the ruin or repair pool. A move extension registers one in `add_moves` like any
  move. The built-in destroy-repair move now shares its ruin, recreate and undo with it
  (`RuinRecreateStep`). Nothing changes for a search that registers no pair: step-limited solves
  are the same, bit for bit (docs/adding-a-move.md, "A ruin and a repair as one move").
- **The Claude Code plugin runs optimaru 0.18.4** (plugin version 1.1.6). Nothing changes in the package.

## 0.18.4

**From 0.18.3.** One fix, for the construction portfolio (`construction.portfolio`): with the
default `"off"` nothing changes, bit for bit. The release also carries the plugin's move to 0.18.3
(below); the package is unchanged by it.

- **The construction portfolio's completion heeds the time limit.** After each portfolio
  entry, the built-in construction that places what the entry left now gets the solve's nearby
  lists and its stop request and time limit (not the `"best"` budget), and the built-in
  constructions (`first_fit`, `cheapest_insertion`) heed `ConstructionSettings::stop_requested`:
  told to stop, they place the rest without a scan (the unassigned list where the use case has
  one, else the ends of the lists in turn, or the first value; such a result can break hard
  constraints, so give a solve the time its construction needs). Before, an entry that left most
  of a large plan unplaced cost a full scan of every position for the rest, past the solve's
  time limit (a 3000-city test: 30 s against a 0.2 s stop, now 0.2 s). With the portfolio
  `"off"`, the default, nothing changes: a step-limited solve ends as before, bit for bit. With
  `"rotate"` or `"best"` the built-in entry 0 stops at the limit too, also when no extension is
  registered: a large solve whose construction outlasts its time limit now ends on time, with
  the rest unassigned or out of place, where it used to end late on a complete construction.
- **The Claude Code plugin runs optimaru 0.18.3** (plugin version 1.1.5). Nothing changes in the package.

## 0.18.3

**From 0.18.2.** The SISR ruin's strings now follow the routes in use, so the default search
takes other paths in vehicle routing, pickup-delivery, container loading, food packaging and
order picking, and in a modeling layer model with a distance; with the default settings, a
step-limited solve of any other use case ends as before, bit for bit. New extension points: a
Kempe chain move in the core, repairs and constructions of your own (`construction.portfolio`),
and use-case move helpers in headers with three opt-in move options. Vehicle routing previews
time-window moves faster, with the same scores. The release also carries the plugin's move to
0.18.2 (below); the package is unchanged by it.

- **A Kempe chain move for assignment solutions, in the core.**
  `optimaru::KempeChainMove<Solution, Relation>` (`core/optimaru/search/moves/kempe_chain.hpp`)
  draws an entity holding value `a` and a second value `b`, collects its connected component
  among the entities holding `a` or `b` under a conflict relation the use case supplies
  (`neighbours`, and optionally `exchangeable` or `draw_partner` for the second value, on a type
  deriving from `optimaru::KempeRelation<Solution>`), and swaps `a` and `b` on the whole
  component in one editor batch with an exact undo. With a complete relation, a solution
  without conflicts keeps none. A component over
  `KempeChainSettings::max_component` or holding a pinned entity is refused. No use case
  registers it, so every default search is unchanged; a use case or a build's
  `MoveExtension` opts in with `engine.add_move_operator(...)` (docs/adding-a-move.md, "A Kempe
  chain move"). New engine test: `kempe_chain_test`.
- **Kempe chain relations see the drawn entity and can refuse members; two more use-case
  helpers in headers.** A relation of `KempeChainMove` may define `draw_partner(solution,
  entity, a, rng)`, which also gets the drawn entity (the form without it still works; with
  both, the move calls this one), and `admit(solution, entity, value, other)`, asked of the
  drawn entity and of every member before it joins: one refusal refuses the step before
  anything is applied. Project job scheduling's decoder gains `serialScheduleInOrder`, the
  serial schedule of a precedence-feasible list, the same schedule as `serialSchedule` keyed
  by the places in the list; both now share one placement step. Employee scheduling's
  `EmployeeWindowSwapMove` moved from `solver.cpp` into `es/search/moves/window_swap.hpp`
  (with `randomShiftFromHotEmployee`, the getter types and `noPenalizedEmployees()` /
  `noShiftsOf()` for a move registered without the calculator), so a build's `MoveExtension` can
  register one with its own window and partners while the ruin window keeps
  `employee_window_max_days`. Nothing else changes: step-limited employee scheduling and
  project job scheduling solves, and seeded Kempe chain runs, end bit for bit as before.
  New checks in `kempe_chain_test`, `pjs_test` and `es_plugin_test`.
- **Use-case helpers in headers, and three opt-in move options.** What four use cases' own
  moves stand on moved out of their solver files into headers under `<ns>/search/moves/`, so
  that a move of a build's own (docs/build-extensions.md, "A build's own moves") can include it
  instead of copying it: facility location's `buildFacilityPreference`,
  `buildNearestConsumers` and `FacilityPlan`, the census, add and pull steps of
  `SwapFacilityMove` (`fl/search/moves/facility_plan.hpp`); tournament scheduling's
  `idealPenaltyFor`, `teamCountTargets` and `drawTeamCountTarget`, `TeamCountMove`'s best-first
  target order (`ts/search/moves/team_count_targets.hpp`); employee scheduling's
  `buildEligibleEmployees` (`es/search/moves/eligible_employees.hpp`); and project job
  scheduling's serial schedule decoder, `serialSchedule`, `justifyRight`, `earliestDelay`,
  `latestStart` and `occupy`, which `SerialScheduleMove` now calls
  (`pjs/search/moves/serial_schedule.hpp`). A solve with a step limit ends on the same solution
  and score as before, bit for bit. New, all off by default: facility location's
  `custom_moves.open_facility` (`OpenFacilityMove`: open a closed facility and let it pull the
  consumers nearer to it, the one move that reaches a solution with one facility more), and
  employee scheduling's `custom_moves.employee_window_partners` (the window swap tries that
  many partners and proposes the best scoring swap; default 1) and
  `custom_moves.employee_window_eligible_partners` (draw the partners among the employees with
  the seed shift's skill who are not on leave on it; the window's other shifts are not checked).
- **Constructions of your own, tried across the starts.** A use case or a plugin registers
  construction heuristics for a solution type with `ConstructionExtension` and
  `register_construction_extension` (`core/optimaru/construct/construction_extension.hpp`), and
  `config.construction.portfolio` (every use case) decides what a solve does with them, after the
  use case's own or the built-in construction: `"off"` (the default) runs that one only and a solve
  is unchanged, bit for bit, whether or not any construction is registered; `"rotate"` gives start
  `i` of a multi-start run construction `i mod n`, so one start is the same solve as `"off"`;
  `"best"` runs every construction on every start and keeps the best, within
  `config.construction.portfolio_seconds` (default `0`: a tenth of the time limit). A caller's
  warm start runs none. A `RepairOperator` is a construction too
  (`ConstructionPortfolio::add_repair`), so one insertion heuristic serves as a repair and as a
  construction. Use cases that lay out their start before the engine (knapsack, max cut,
  quadratic assignment, bin packing, box sizing, container loading, assembly line balancing,
  semiconductor scheduling, employee scheduling, pickup and delivery) mark that start as their
  own (`ConstructionSettings::prebuilt`), so a portfolio can replace it. Docs:
  [Constructions of your own](https://github.com/optimaru/optimaru/blob/main/docs/build-extensions.md#constructions-of-your-own).
- **A repair of your own beside the greedy one.** `Solver::add_repair_operator` registers a
  `RepairOperator` (`core/optimaru/insert/repair_pool.hpp`), the repair counterpart of a custom
  ruin: every ruin and recreate of the search (the destroy-repair move, the iterated local
  search, the stagnation kick) now draws a repair from a pool of the greedy repair and the
  caller's, under the same adaptive selection the ruins have, and credits it with the outcome.
  Any ruin, the built-in SISR and route ruins included, can so be paired with a repair that
  rebuilds in a way the greedy insertion cannot, instead of a move that carries its own ruin and
  repair. Without a
  custom repair nothing is drawn for the repair and every search is unchanged, bit for bit. Docs:
  [A repair of your own](https://github.com/optimaru/optimaru/blob/main/docs/adding-a-move.md#a-repair-of-your-own).

- **Vehicle routing previews moves on a plan with waiting without walking the route.** Where a
  time window opens after a vehicle leaves, a candidate route's arrival times depend on its
  order, so until now every move preview on such a plan (the Solomon and Gehring & Homberger
  instances, and most plans with time windows) wrote the candidate route out and walked it:
  `maxEndTimeCost`, and `vehicleMaxEndTimeCost` on every plan, re-costed it visit by visit. Each
  piece of a candidate route is now one time-window segment (Vidal et al. 2013, fitted to the
  engine's rule that a late visit does not move the clock back; `vrp/model/time_segments.hpp`),
  so its end time and an on-time piece cost O(1), and a late piece is walked only until its
  arrival times rejoin the ones it has now. Both scoring paths use it, the monolithic calculator
  (`vrp.solve(plan)`) and the constraint assembly (`constraints=[...]`, and every plan with a
  vehicle limit), on a plan without breaks whose visits have one window each. The route policies
  that a vehicle leaves unset (`maxTravelTimeCost`, `maxRouteDurationCost`, `maxStopsCost`,
  `minCapacityUtilizationCost`, `maxRouteRadiusCost`) answer 0 without the route written out, and
  `vehicleFixedCost` answers from the pieces. Scores are unchanged, bit for bit: a solve with a
  step limit ends on the same plan and score as before. 100,000 steps run 1.30× faster on
  average over 18 Solomon and Gehring & Homberger 200/400 instances with vehicle limits (1.13× on
  R101 to 1.57× on C201; wide windows gain most) and 1.38× on six of them through `vrp.solve`;
  CVRP is not slower (1.02× on four X instances). Paired 30-second solves on 38 instances: 10
  shorter, 28 equal, none longer.

- **The SISR ruin's strings follow the routes in use.** `sisrRuin` caps a string at the average
  route length, as in the paper, but averaged over every list, idle vehicles included: on a
  fleet where most vehicles stay home (the Solomon and Gehring & Homberger fleets, a large CVRP
  fleet) that capped every string at a visit or two. It now averages over the lists that hold
  visits (and stops walking the seed's neighbours once every such list is cut, since an empty
  one is never cut). The settings and their defaults are unchanged. Every sequence use case that
  sets a nearby distance draws this ruin, so its solves take other paths than before: vehicle
  routing, pickup-delivery, container loading, food packaging, order picking, and a modeling
  layer model with a distance; the benchmark results text of those use cases was not measured
  again. Paired 30-second solves of the vehicle routing defaults (seeds 1 and 2, shorter /
  equal / longer): Gehring & Homberger 200/400, 72 pairs, 40/11/21, 0.33% shorter on average;
  Solomon, 56 pairs, 21/19/16, 0.12% shorter; CVRP Set X, 48 pairs, 24/8/16, 0.11% shorter.
  New engine test: the SISR string cap.

- **The Claude Code plugin runs optimaru 0.18.2** (plugin version 1.1.4). Nothing changes in the package.

## 0.18.2

**From 0.18.1.** A build's own moves reach every use case through the core; nothing changes in
a search without such a build, and a build that defined `register_moves` moves it to
`MoveExtension` (below). The release also carries the plugin changes below.

- **A build can add moves to every use case, through the core.** The extension point of
  "A build's own moves" (docs/build-extensions.md) moved from fourteen solver files into the core: a
  build implements `optimaru::MoveExtension<Solution>` (`core/optimaru/search/move_extension.hpp`)
  in `<ns>/ext/moves.hpp` and registers it with one line, and `Solver::solve` hands every engine
  of that solution type to it once, before its first solve, on every path and every start.
  All 24 use cases include the header when a build has one (bed allocation, conference
  scheduling, flight crew scheduling, food packaging, maintenance scheduling, max cut, meeting
  scheduling, quadratic assignment, sports league scheduling and task assigning are new), and
  `Solver::settings()` gives the build its run settings. The per-use-case
  `<ns>::ext::register_moves(engine, config, problem)` call is gone. Nothing changes without
  such a header: no search, setting or score. **For builds:** a header that still defines
  `register_moves` compiles, but its moves are no longer added; move the body into
  `MoveExtension::add_moves` (the build's run settings are `engine.settings().run.extension`,
  the use case's own `Config` fields do not reach it) and register the class.
- **The Claude Code plugin runs a pinned release.** The plugin now starts the MCP server from a
  lockfile in the plugin (`uv run --frozen` on its own `server.py`) instead of the newest release
  at every start, and carries an icon: the form the plugin directory's review accepts. It runs
  optimaru 0.18.1 until the plugin is updated. Nothing changes in the package.
- **A second plugin, `optimaru-cloud`.** The marketplace also lists a plugin that runs nothing on your machine:
  it connects Claude Code to the hosted MCP server of the optimaru API with your API key, which
  reads your account's product data (read-only) and solves use cases on the API.
- **Each plugin folder has its own README.** It says what the plugin runs, sends and fetches; the
  plugin directory reads it from the plugin folder. The local plugin's `pyproject.toml` lost its
  `[tool.uv]` table, which the plugin directory's review refuses (uv already treats a project with no build system
  as one it does not install).
- The local plugin hands its key to the server as `CLAUDE_PLUGIN_OPTION_API_KEY`, the name the
  plugin directory accepts; its `server.py` passes it on as `OPTIMARU_API_KEY`.
- Both plugins name the privacy policy, the terms of service, the contact page and their
  documentation (`privacyPolicyUrl`, `termsOfServiceUrl`, `supportUrl`, `documentationUrl`), which
  the plugin directory lists. `optimaru-cloud`'s homepage is the product page of the hosted server.

## 0.18.1

**From 0.18.0.** No code changes: the package solves as 0.18.0 does. The release carries reworded
documentation and docstrings, and puts the MCP server where assistants look for it.

- **The MCP server installs from Claude Code and is listed in the MCP Registry.** This repository
  is a Claude Code plugin marketplace (`/plugin marketplace add optimaru/optimaru`, then
  `/plugin install optimaru@optimaru`): the plugin starts `optimaru-mcp` with uv and has one
  option, the optimaru API key. With this release, `wheels.yml` publishes `server.json` to
  the MCP Registry as `io.github.optimaru/optimaru`.
- Wording of the solver documentation and of the constraint-spec docstrings.

## 0.18.0

**From 0.17.1.** Breaking in two places. A seeded solve gives another solution of about the same
quality in every use case, because a step now draws one move from a single table, and
`custom_moves.share` means something else, so tune it again if you set it.
`conference_scheduling.demo_conference` and `sports_league_scheduling.demo_schedule` are removed
(call `generate_demo_data()`). Engine: `MoveTable` has a new interface, and
`MoveSelectionSettings::adaptation`, `Solver::add_move_operator(op, weight)` and the extension
point `<ns>/ext/moves.hpp` are new. No setting is renamed and no score changes.

- **A build can add moves to a use case** (`<ns>/ext/moves.hpp`, docs/extending.md "A build's
  own moves"): when a build puts that header on the include path, the fourteen use cases that
  register moves of their own call its `register_moves(engine, config, problem)` for every engine
  they build, after their own moves.
  This repository has no such header: nothing changes in what it compiles or how it solves.
- **Every move is an entry of the step's move table. Results for a given seed change in every
  use case.** A step drew among the built-in strategies, the use case's moves as one group and
  the move mix as another, and inside the use case's share an adaptive wheel then chose between
  each of its moves and the whole mix. Now the table has an entry per move: each built-in
  strategy on its weight (as before), each of the use case's own moves on an equal part of
  `custom_moves.share` (with `n` moves, `1 / (n + 1)` each, the last part staying with the small
  moves), and each small move (change, swap, relocate, 2-opt, ...) on its `moves` weight's part
  of the steps left. One draw picks the step's move; the wheel is gone, and the shares are
  fixed for the whole solve by default. No setting is renamed or removed and the defaults keep
  their values; what `custom_moves.share` means changed as described (it was the share of steps
  on which the wheel chose, the mix among its arms: a use case with one move and a share of 0.2
  now gives that move 0.1 of the steps the strategies leave), so a seeded solve gives another
  solution of about the same quality. Measured against 0.17.1 on the benchmark instances of 21 use
  cases (vehicle routing is below; pickup and delivery and container loading were not run), at
  30 s and at 3 s: level overall (72 runs ahead, 104 equal and 70 behind at 30 s; 79, 95 and 72
  at 3 s). If you tuned `custom_moves.share`, tune it again. Assignment
  use cases without moves of their own draw the same moves in the same proportions as before;
  on sequences, a small move that does not apply where it was drawn (2-opt on a list of one
  element) is now made as a relocate, where the draw was among the applicable moves before. A
  move the solution can never make (a tail swap with one list) has no share, as before. School
  timetabling is ahead at 3 s (10 of 12 runs) and level at 30 s (5 of 12), and facility
  location is behind at 30 s by 0.3% of its cost (9 of 12 runs).
- **Vehicle routing lets the shares follow each move's gain** (see the engine setting below),
  by a factor between a half and two: ahead of 0.17.1 on 26 of 36 runs at 30 s and 23
  of 36 at 3 s on the benchmark instances (0.2% of the cost on average).
- **A use case's move can take a weight**: `Solver::add_move_operator(op, weight)` (1 by
  default; a weight that is negative or not finite is refused). Tournament scheduling gives its
  team-count move 0.02: one draw of it costs many times a swap, and with an equal part it took
  the time the swaps need.
- **Engine: the table can follow what each move finds** (`MoveSelectionSettings::adaptation`,
  1 = off, the default). Above 1, an entry's share is scaled by its gain per unit of work over
  the table's mean, by a factor held within `1 / adaptation` and `adaptation` (the scaled shares
  are then brought back to a sum of 1). The work is
  counted (`Editor::work()`: writes, scores and previews), not timed, so a seeded solve
  repeats. Vehicle routing sets 2. It is a setting of the engine, not of `SolverConfig`.
- **`MoveTable` has a new interface** (engine header `search/move_table.hpp`): it is built from
  the settings, `StrategyShares`, the use case's moves and `MoveMixSampler::kinds`, and
  `MoveTable::add_strategy`, `MoveTable::Pick` and `Solver::choose_move` (with its `MoveChoice`)
  are gone. `MoveMixSampler::sample` takes the kind the table drew.
- **Breaking: `conference_scheduling.demo_conference` and `sports_league_scheduling.demo_schedule`
  are removed.** They were aliases of `generate_demo_data`, the name of both functions since
  0.5.1; call `generate_demo_data()` instead (same arguments, same instance). The other three
  names from before 0.5.1 (`order_picking.build_demo_data`, `meeting_scheduling.demo_data` and
  `tournament_scheduling.models.demo_data`) remain as aliases.

## 0.17.1

**From 0.17.0.** Additive: three Enterprise constraint specs for box sizing,
`EnterpriseConstraint.parameter_kinds()`, and enums in employee scheduling's schema. No score
and no accepted input changes.

- **Box sizing declares three Enterprise constraints (150 in all, in twelve use cases).**
  `min_box_fill_cost` (shipments that fill too little of their box), `allowed_box_cost` (parcels
  that may ship only in listed boxes) and `parcel_clearance_cost` (room for cushioning around
  listed parcels): declared, checked and sent to the API like the others, refused by this engine
  with `optimaru.EnterpriseOnlyError`. Box sizing's bindings include a build's
  `bs/ext/constraints.hpp` when it exists, like the other use cases with such constraints.
- **`EnterpriseConstraint.parameter_kinds()`** says what each domain parameter of a spec takes:
  the kind's name and its one-sentence description, or the allowed words. For forms and
  references that show the parameters (the optimaru console reads it).
- **Employee scheduling: constraint parameters that take one of a few words list them in the
  JSON schema.** `rolling_window_cost.measure`, `shift_near_day_off_cost.days` and
  `max_distinct_locations_cost.period` are enums in `SchedulingInput`'s schema (they were plain
  strings, checked only when the spec was built). The values accepted are the same.

## 0.17.0

**From 0.16.0.** No API is removed or renamed. New: 87 more Enterprise constraint specs in ten use
cases (147 in all), six parameter kinds for them and `course_ids` on school timetabling's table.
Fixed: scores that were wrong in routing and in several scheduling use cases, and inputs that used
to be read out of bounds are now refused. A score changes only in the cases each entry names, and
input that an entry lists as refused now raises `ValueError` or fails validation.

- **87 more Enterprise constraints, in ten use cases (147 in all).** Declared, checked and sent
  to the API like the first 60; this engine still refuses to score them
  (`optimaru.EnterpriseOnlyError`). `<use case>.constraints.enterprise_constraints()` lists them
  and each use case's guide has the table: school timetabling 24 (daily periods, spans, gaps and
  lunch breaks for teachers and classes, course relations and spacing, subject load and
  succession, standby teachers), vehicle routing 19 (time gaps and synchronized arrivals between
  visits, first/last stops, direct sequences, per-visit vehicle costs, continuous work, time in
  vehicle, fleet size and makespan), pickup and delivery 10, employee scheduling 11 (working
  weekends, rolling windows, continuous weekly rest, site changes), order picking 8, bin packing
  6, container loading 5, facility location 2, project job scheduling 1, task assigning 1.
  Their parameters use six new kinds (`label_pairs`, `label_numbers`, `label_counts`,
  `index_counts`, `index_pair_numbers`, `whole`), and a spec may name parameters that bound each
  other (`ordered`): a first period after the last one is refused when the pick is made. School timetabling's table (`canon.Timetable`) also carries `course_ids`, per
  course key the ids of its member courses, filled by `convert_problem`.
- **Routing fixes (vehicle routing, pickup and delivery).** Scores and accepted input change:
  - Pickup and delivery: a request left out of every route costs `unassigned_requests_cost` 1 at
    least (`max(1, service minutes)`), on the monolithic, incremental and plugin scores alike. A
    request whose pickup and dropoff service take under 60 seconds together (the default is 0)
    used to cost 0, so leaving every such request out scored `0hard/0medium/0soft` and beat any
    route. Scores change only for plans that leave such a request unassigned (medium -1 each),
    and solves of such requests now route them; requests with a minute of service or more score
    as before.
  - Vehicle routing: the full score summed a route's demand in 32 bits, so `calculate_score`
    and the `plan.score` of a solve on the four core constraints missed an overload past 2^31
    that the search had seen. It is summed in 64 bits now.
  - Vehicle routing refuses negative `capacity`, `capacities`, `demand`, `demands` and
    `service_duration` (`VehicleModel`, `VisitModel`, and the compiled plan with `ValueError`),
    an `unassigned_penalty_minutes` below -1 and negative values in given matrices: a negative
    service duration made the lateness previews disagree with the score and paid for leaving a
    visit out.
  - Pickup and delivery refuses a request with a `required_vehicle` whose stop another vehicle
    pins (`PdpInput`, and every solve of a compiled plan): it could never be served as asked.
  - Both refuse a compiled plan whose indices name nothing it has (a visit's or stop's
    `location_index`, depot and profile indices, route, pinned and pool indices, a request's stop
    indices, matrix shapes), when the plan is made and at every solve and score, since
    `plan.vehicles` can be assigned after construction; such values were read out of bounds.
- **Fixed: scheduling use cases (scores and input checks).** Scores change only where noted.
  - Flight crew scheduling: a seat with `required_skill=""` (the default) needs no skill; it used
    to cost -100 hard whoever filled it, so such a schedule was never feasible. A flight that
    arrives before it departs is refused (`ValueError`); its conflicts and unavailable days went
    unscored.
  - School timetabling: `teacher_conflict_cost` counts a teacher listed twice on one merged
    lesson (parallel sections sharing a teacher) the same on every path, C(n, 2) per teacher and
    slot as the fast path does; a `constraints=` solve used to disagree with its own full recompute.
    `convert_problem` refuses repeated subject, teacher, class, room and course ids and a course
    id that is also a `parallel_group` name (they used to drop or merge entries silently).
  - Employee scheduling: `target_days_off_cost` counts a target day no shift starts on (such as
    one after the last shift) as a day off, and a repeated day once; it used to ignore days past
    the last shift, so `min_count` could be out of reach.
  - Bed allocation: a stay with `specialty=""` (the default) is charged by neither specialty
    constraint; it used to cost 10 soft per night in every department.
  - Conference scheduling: a timeslot that ends before it starts is refused (its penalties became
    rewards), as are a talk type, speaker or `slot_room` out of range on an engine object (they
    read out of bounds); `set_assignment` checks its values.
  - Meeting scheduling: a negative `grain_index` is refused (`overtime_cost` charges the last
    grain index, so it became free or a reward).
  - Maintenance scheduling: a solve of jobs with no crew or no working day raises `ValueError`;
    it used to return every job unassigned at (0, 0).
  - Engine objects changed from Python after a first score or solve (flight crew, school
    timetabling, conference, meeting, maintenance, bed allocation) are prepared again by every
    scoring or solving call; they used to be scored on the tables of the first call.
- **Input checks and stale-state fixes in eleven use cases.** Inputs that used to be read out of
  bounds, wrap an integer or size a table by a stray number are now refused with `ValueError`,
  and two score paths that disagreed agree. What a caller can notice:
  - *Food packaging.* A schedule changed after a score or a solve (jobs added, pins set, lists
    or the cleanup matrix replaced) is validated and prepared again at every Python entry point
    and in `Solver::solve` (before: pins set after a first solve were ignored, a job added was
    read out of bounds). A product pair with no cleaning time now raises on every score path;
    the `constraints=` path used to score it as -1 minute. `solve` refuses up front a problem
    whose search could put two such jobs next to each other (before: the default solve threw
    partway through). A negative `cleaning_durations` value is refused (it became "no entry").
    Times beyond +-2^40 minutes and durations adding up past 2^31 minutes are refused.
    `update_shadow_variables` and `improve_operator_assignment` validate the lists they walk.
  - *Sports league scheduling.* A `round` outside the rounds list is refused (`set_assignment`,
    every scoring and solving call). Fields replaced after a score are prepared again. Round
    indices may be any distance apart: the tables are sized by the round count, no longer by
    the largest `Round.index` (scores unchanged; C++ `LeagueSchedule::roundIndexOf` and
    `maxRoundIndex` are now in that dense numbering).
  - *Tournament scheduling.* Team and day indices of assignments and unavailability penalties
    are checked (`ScoreCalculator::validate`) by `set_assignment`, scoring and solving.
  - *Facility location.* A `facility` outside the facility list is refused by `set_assignment`,
    scoring, solving and the summary getters (`total_cost`, `used_facility_count`,
    `total_distance_meters`); a coordinate that is not finite (or more than 2^53 m away) is
    refused by `Location.distance_to` and by scoring.
  - *Task assigning.* A solve with `constraints=` reported `score_soft1` one too low and
    `score_soft2` 10^7 short once the weighted end times reached 10^7; `soft1` is now the whole
    10^7 units of the soft-level `squared_makespan_cost` picks and `soft2` the rest. New input
    bounds: `min_start_time` at most 2^20 minutes (a time counted from an epoch lost the
    priority level to rounding), `base_duration` at most 2^26, durations at the slowest
    affinity adding up to at most 2^26 minutes.
  - *Semiconductor scheduling.* With a machine listed twice among an operation's options at
    different durations, the decoder now runs the option the scorer reads (the last one);
    before, choosing the first cost 1 hard `machine_eligibility_cost` per assignment. Results
    change only for such operations.
  - *Knapsack, bin packing, max cut, assembly line balancing.* Weights, values, resource
    usages, edge weights and task durations must each add up to at most 2^53 (two knapsack
    items of weight 2^62 wrapped the load and scored as feasible). *Project job scheduling:* a
    resource's capacity plus the largest requirements of all jobs must fit 2^31 - 1, where the
    daily sums are kept.
  - *Bin packing, assembly line balancing.* `bin_loads()` refuses a bin outside -1..items - 1;
    a station (or `fixed_station`) at or above max(task count, 2^20) is refused by
    `set_assignment`, `station_loads()`, scoring and solving, in place of a table of that size.

## 0.16.0

**From 0.15.0.** Breaking only for code that set the opt-in cooperative parallel starts of 0.15.0:
`run.cooperation_interval`, `run.cooperation_seconds` and `run.cooperation_margin` are removed and
refused by name. A solve that left them at their defaults gives the same results as on 0.15.0. New:
an extension point for a build's own run settings and search hooks (`optimaru/ext/run.hpp`), and
benchmark tables of the gap to the best known by time budget.

- **Removed: cooperative parallel starts.** The three settings added in 0.15.0,
  `run.cooperation_interval`, `run.cooperation_seconds` and `run.cooperation_margin`, are gone,
  with `core/optimaru/search/cooperation.hpp`. Parallel starts are independent again, as before
  0.15.0. A config or a request's `solver_parameters` that sets one of them is refused by name,
  like any unknown setting. A solve that left them at their defaults gives the same results as on
  0.15.0.
- **Extension point: a build's own run settings and search hooks.** A build that supplies
  `optimaru/ext/run.hpp` (and `optimaru/ext/python_config.hpp` for its Python settings) on the
  include path can carry settings of its own on every start of a solve, act once per multi-start
  run and per start (`Solver::solve_multistart`, `solve_parallel_starts`), and look in at the head
  of a step, where it may hand the search a better best to go on from. A compiled `SolverConfig`
  may name the group of such a setting in `_optimaru_fields` (`optimaru/_config.py`). This
  repository has no such header, so the engine compiles to what it was; `StopCondition` gains
  `interrupted()` and `pause()` for such a hook. `docs/extending.md` describes it.
- **Benchmarks: gap to the best known by time budget.** The engine alone, single-threaded, on
  public sets with best-known solutions at 10 s and 60 s per instance (and 300 s on CVRPLIB Set X):
  Set X, Solomon, Gehring & Homberger, Li & Lim, all 160 Falkenauer bin packing instances, QAPLIB
  and SALBP-1, one seed per instance and budget, with three seeds on ten Set X instances to show
  the spread. Each set's README has the mean and median gap, the runs at the best known and within
  1% and 2%, and the mean gap by size or class; `benchmarks/README.md` has the summary and the
  protocol. `scripts/publish_benchmarks.py` writes the tables from `budgets/` (`--engine` names the
  engine measured, `--side-by-side` how many runs shared the machine) and the homepage's
  `src/data/benchmarkBudgets.ts`.

## 0.15.0

**From 0.14.0.** Additive. Every use case gains minimal-disruption replanning (`DisruptionCost`)
and recommend/explain for placements; eleven use cases declare 60 Enterprise constraints, which
this engine refuses with `optimaru.EnterpriseOnlyError` and the optimaru API solves for Enterprise
accounts; `constraint_info()` has one more row (`disruption_cost`, off by default). New: the
generic modeling layer `optimaru.modeling`, an MCP server (`optimaru[mcp]`) and opt-in cooperative
parallel starts. A default solve searches as before.

- **MCP: `recommend` and `explain`.** The MCP server's two new tools answer on a solution, locally
  and without solving, through `recommend_placements` and `explain_placements`: the best places
  for one element (`top`, 5 by default, at most 50) and, per placed element, what it costs, per
  unplaced one, what blocks it (each list cut to `top`, 20 by default, at most 50, with the full
  counts). They read the solution and request as `score_solution` does.
- **Enterprise constraints, declared in the open-source package.** Eleven use cases gain 60
  constraints of the Enterprise edition (vehicle routing 12, pickup and delivery 8, employee
  scheduling 8, school timetabling 6, task assigning 6, order picking 5, and three each for bin
  packing, container loading, facility location, maintenance scheduling and project job
  scheduling), listed by `<use case>.constraints.enterprise_constraints()`. They are
  `EnterpriseConstraint` specs (`optimaru/_constraint.py`) with the five knobs and parameters of
  their own, checked when made; they are not in `get_constraints()` or `constraint_info()`, and
  travel to the optimaru API like any other pick. This engine does not score them: a local
  solve, `constraint_costs()` or `score()` with one raises the new `optimaru.EnterpriseOnlyError`
  (a `ValueError`). The engine's pick reader (`refuse_unscored` in
  `core/optimaru/python/constraint_binding.hpp`, and employee scheduling's factory) lets a pick
  whose name the build does not score raise its own error in place of "unknown constraint".
  Beside it is an extension point, `ConstraintExtension<Assembly>` (and `es::ext::build` in
  employee scheduling's factory): a build that has a use case's `<ns>/ext/constraints.hpp`
  adds components for picks the default assembly does not hold, and marks their spec classes
  `scored_here`. This repository has no such header; nothing changes in how it solves.
  The MCP server's `describe_use_case` lists them (`enterprise_constraints`, with their
  parameters), and its `solve` takes them like other picks.
  School timetabling's table (`canon.Timetable`) now carries the problem's ids
  (`teacher_ids`, `class_ids`, `course_subject_ids`, filled by `convert_problem`) for constraints
  whose parameters name them, and `convert_solution` counts a picked constraint of that kind at
  its pick's weight when a build scores it.
- **Replanning with minimal disruption, in every use case.** A new engine constraint,
  `DisruptionCost` (`core/optimaru/score/disruption_cost.hpp`), charges each entity a reference
  plan placed that is now elsewhere: per value on assignments, per list on routes and sequences
  (unassigned included), plus an optional `predecessor_weight` per element whose predecessor
  changed. It is incremental and verified by `ScoreChecks::Full`. Every use case has its spec
  (`constraints.DisruptionCost(reference=<the earlier plan>, weight=...)`, matched by id like
  `with_initial_solution`; a request use case takes it in `constraints=`, and on the API the
  plan travels inside the pick) and a `disruption()` report (`DisruptionReport`: changed count,
  by unit, reordered); a model use case's `models.disruption_reference(problem, plan)` gives the
  reference a compiled problem's solve takes. `constraint_info()` lists it last, with
  `default_enabled` false; it is in no default set, so a default solve is unchanged (checked with
  the same seed and step limit on six use cases).

- **Your own problem, in Python: `optimaru.modeling`.** A new subpackage (not a use case)
  defines a problem without C++ and solves it with the same engine. An `AssignmentModel`
  (every entity takes one of the values, optionally none) or a `ListModel` (elements in
  ordered lists, optionally left out) holds the decisions; each constraint is a Python
  function of one unit (a value and its entities, a list and its elements), which the engine
  re-asks only for the units a move touched, or of the whole solution (`scope="global"`), on
  the hard, medium or soft level with a weight. A model can carry scenarios: a constraint
  with a risk measure (`expected`, `quantile`, `cvar`, `worst_case`) is evaluated per
  scenario, summed per scenario and aggregated over the solution's totals. `solve`,
  `calculate_score`, `constraint_costs`, a grouped `SolverConfig` and `on_new_best` work as
  in the use cases; a model solves single-start and on this machine only (with an API key
  set, `solve` refuses it). `setup.py` builds its extension, `optimaru.modeling._engine`,
  with every use case or when `OPTIMARU_USE_CASES` names `modeling`; CI tests it in a job of
  its own. Guide: `docs/modeling.md`; notebook: `examples/modeling.ipynb`; a knapsack and a
  capacitated vehicle routing model score as the built-in use cases do
  (`tests/modeling/test_parity.py`). No default solve changes.

- **Docs: a front page for newcomers.** The README opens with what optimaru is, a route map drawn
  by the vehicle-routing notebook (`docs/assets/vehicle-routing-routes.png`), the CVRPLIB Set X
  benchmark in one line, the 24 use cases linked to their guides and a ten-line example; the
  details that were there before follow below. The docs home page gets the picture, the benchmark
  line and the linked table; the PyPI page the picture and the benchmark line. Every notebook in
  `examples/` has an "Open in Colab" badge and a first cell that installs optimaru where it is
  missing. GitHub Discussions is linked from the README,
  `CONTRIBUTING.md` and the issue chooser.

- **An MCP server for AI assistants, and llms.txt.** `pip install "optimaru[mcp]"` installs the
  official MCP Python SDK and `optimaru-mcp` (also `python -m optimaru.mcp`), a stdio server with four
  tools: `list_use_cases`, `describe_use_case` (constraints and the input's JSON schema), `solve`
  (locally, or on the optimaru API when `OPTIMARU_API_KEY` is set; the time limit is capped by
  `OPTIMARU_MCP_MAX_SECONDS`, 60 by default, with one search start) and `score_solution` (the score
  and every constraint's raw cost, without solving). The tools are plain functions of
  `optimaru.mcp` too. `_api.model_solve` records its model as the decorated `solve`'s
  `problem_model`. The docs site now carries `llms.txt` and `llms-full.txt` (llmstxt.org), written
  by `scripts/llms_txt.py` from the page list the navigation is built from, in every version and,
  for the newest release, at the site root; new page "Using optimaru from an AI assistant".

- **Docs: "Coming from another solver"** (`docs/coming-from-another-solver.md`), for people who
  model with a local-search constraint solver or a MIP/CP modeling tool: decision objects and
  domains, ordered-list variables, incremental scoring, score levels, pinning, warm starts, stop settings
  and parallel starts mapped to optimaru's names, how to port a model onto a use case, and how a
  constraint of their own becomes a component (with links to the extending guides).
- **Recommend and explain placements, in every use case.** `<package>.recommend_placements(solution,
  target, top=5, constraints=None)` scores every place of one element (every position of every list)
  or every value of one entity and returns the best `top`, each with its score, the score change and
  the constraints whose weighted total changes; `<package>.explain_placements(solution,
  constraints=None)` gives each placed element the score with it taken out (each placed entity: at
  its best other value), by constraint, and each unplaced one its best place and the constraints in
  the way. Both run locally like `constraint_costs`, change nothing and are keyed by the use case's
  ids. Pickup and delivery places a request (its pickup and dropoff together); a grouped visit or
  request is refused; semiconductor scheduling, whose values are decode priorities, raises
  `NotImplementedError`. Vehicle routing and employee scheduling also answer on a request
  (`models.recommend_request`, `models.explain_request`). The engine part is
  `core/optimaru/insert/placement_analysis.hpp`, bound by `core/optimaru/python/placement_binding.hpp`.
  Default solves are unchanged.

- **Cooperative parallel starts (opt-in).** `config.run.cooperation_interval = K` makes the
  parallel starts meet every K steps: each publishes its best, and a start whose best lags the
  best of all by more than `config.run.cooperation_margin` (a fraction of the soft score, any hard
  gap counts; default 0) goes on from that best with its own random stream. The meetings are
  synchronous, so a run with a seed and a step limit stays reproducible.
  `config.run.cooperation_seconds = T` meets every T seconds instead and never waits (not
  reproducible). Every use case gets them through its `SolverConfig`, whichever pool runs its
  starts (`Solver::solve_multistart`, `solve_parallel_starts`); the engine part is
  `core/optimaru/search/cooperation.hpp`. Off by default: a default solve gives the same results
  as before. On vehicle routing instances of 500 to 1,000 customers it lowered the mean gap in 17
  of 20 measured cells at equal wall clock and thread count; on pickup and delivery, employee
  scheduling and school timetabling it made no consistent difference (`docs/use-cases/README.md`).

## 0.14.0

**From 0.13.0.** Additive: vehicle routing gains reload stops, so a vehicle can make several
trips a day (`VisitModel.reload`, `VehicleMetrics.trips`); `VehicleMetrics.stops` no longer counts
reload stops. Plans without reload stops score and search as before. Hosted solves keep the HTTP
status of malformed error responses.

- **Vehicle routing: several trips per vehicle.** A visit with `reload=True` (C++
  `Visit::reload`) is a reload stop, usually at a depot: the vehicle takes on there the
  depot loads of the visits up to its next reload stop, so a route makes one trip more per
  reload stop it holds. With one in the plan the capacity costs hold the most a route
  carries at any one point, per trip (a load picked up on the route rides on past it), as
  does the group operators' insertion scan. A reload stop has no demand, does not count
  toward `max_stops`, and is optional (left off every route it costs nothing unless its
  `unassigned_penalty_minutes` says otherwise). `VehicleMetrics.trips` counts a route's
  trips, `VehicleMetrics.stops` no longer counts reload stops, and unused reload stops are
  not listed in `RouteSolution.unassigned`. Plans without reload
  stops score and search as before. The guide's "Several trips: reload stops" has the
  recipe for up to k trips per vehicle.

- Hosted solves preserve the HTTP status in `ApiError` when an error response has an invalid
  reason or its body cannot be read. Transient HTTP failures remain eligible for polling retries.

- **Benchmarks: every table measured again, on 0.12.1 and 0.13.0.** All 31 published data sets,
  school timetabling's track-1 table and container loading's two engine-only tables were run again
  on 2026-11-29/30 on the same Apple M4 Max Mac, on 0.12.1, with the engine's runs of the use cases
  where 0.13.0's search change shows on the benchmark instances (pickup and delivery, bin packing,
  box sizing, project job scheduling) and of school timetabling's ladder measured again on 0.13.0.
  Box sizing and container loading now give CP-SAT eight workers like the other tables, and the
  VRPTW tables were measured four runs side by side. `benchmarks/README.md` says how far the numbers
  repeated against the tables they replace.
- Docs brought up to 0.13.0: the facility-location guide states the 0..2^53 range of a given
  `distances` matrix and of the weighted distances, the vehicle-routing Python page lists
  `Vehicle.unit_distance_cost`, the pickup-and-delivery guide no longer says vehicle routing
  cannot carry pairs, and the solve walkthrough says that a use case's move that finds nothing
  hands its step to the move mix.

## 0.13.0

**From 0.12.1.** Breaking for school timetabling's Python API, which now has the shape of the
other request use cases (its request and response models are unchanged). A use case's move that
finds nothing hands its step to the move mix (of the engine changes, only this one alters seeded
results: pickup and delivery, bin packing, box sizing and project job scheduling);
vehicle routing gains loads picked up on the route and a price per meter per vehicle, facility
location weighted and given distances; a step-by-step extending guide.

- **A use case's move that finds nothing no longer costs a step.** When a move registered with
  `add_move_operator` returns `false` from `apply()`, the step goes to the move mix instead of
  being lost, and the adaptive selector hears nothing. Before, the selector kept drawing such a
  move at the weight its last success earned, so a move that is possible only now and then could
  take most of the steps without doing anything (an operator that always fails took 19,961 of
  20,000 steps on a 100-city tour, which then never got shorter than its construction). Seeded
  results change only where a use case's move returns `false`. Of the fourteen use cases with
  moves of their own, four search differently on their benchmark instances (seeded, step-limited,
  against 0.12.1; an earlier version of this entry named pickup and delivery only, from a screen on
  the tests' small instances): pickup and delivery (60 requests, 8 vehicles, 24 seeds: 0.9% shorter
  at 200,000 steps from scratch, 16 of 24 seeds better, seed noise at 20,000 steps and from a rough
  plan; all 56 Li & Lim instances, 3 seeds at 2,000,000 steps: 159 of 168 runs identical, 1,232
  vehicles against 1,230), bin packing (other search paths, the same final scores on its benchmark
  instances), box sizing (6 better and 7 worse of 240 runs, the rest equal) and project job
  scheduling (48 better and 35 worse of 240). A built-in strategy that finds nothing still skips
  its step.
- **`ScoreChecks::Full` no longer flags a correct objective with a large soft score.** The check
  allowed the soft level 1e-6 of difference from the recompute, which a sum taken in another
  order exceeds by itself once the soft score is large (box sizing's -1,873,706,508.69 differs in
  the last two digits): it now also allows a relative 1e-12. With `full_assert=True` and large
  weights, box sizing failed on 18 of 40 seeds of its own test instance; none fail now.
- **Breaking: school timetabling has the shape of the other use cases.** Its pydantic layer is
  a whole request, like vehicle routing, pickup and delivery, order picking and employee
  scheduling: `solve()` takes the compiled problem, solves it in place and returns it, and
  `models.solve_request()` takes the request. The request and the response
  (`TimetableRequest`, `TimetableResultModel`) are unchanged, so a client that sends requests
  needs no change. What replaces each removed name:
  - `st.solve(problem_dict, ...)` → `converted = st.convert_problem(problem_dict)`,
    `st.solve(converted.table, ...)`, `st.convert_solution(converted, constraints=...)`; or
    `st.solve_request(TimetableRequest(model_input=problem_dict, ...))`. `solve` takes the
    keywords every use case's `solve` takes and refuses anything but a `st.Timetable`
    (`TypeError`, naming `solve_request`); with an API key set it is refused like the
    compiled `solve` of the other request use cases, and `solve_request` goes to the API.
  - `solve(mode="quickstart")` → a request with `mode="quickstart"`, or the quickstart
    domain's own `optimaru.school_timetabling.quickstart.solve(table, ...)` on a
    `quickstart.convert_problem(...)` table.
  - `solve(weights={...})` → `config.cost.weights` (`st.ObjectiveWeights`) on the compiled
    path, the request's `weights` field on the request path; `convert_solution(weights=...)`
    reports at them.
  - `solve(initial_solution=...)` → `st.with_initial_solution(request, solution)` (new, as in
    the other request use cases), or `st.inject_solution(converted, lessons)` before
    `st.solve(converted.table)`: a table that holds placements is the warm start.
  - `constraints.Assembly` → a pick list: `get_constraints([...])`, or the defaults edited in a
    comprehension (`[TeacherGapCost(weight=40) if c.name == "teacher_gap_cost" else c for c in
    get_constraints()]`). `constraints=` no longer takes constraint names; pass specs
    (`constraints.spec_named(name)` builds one).
  - `st.canon.X` → `st.X`: `Timetable`, `Lesson`, `Solver`, `SolverConfig`, `ObjectiveWeights`,
    `DecomposedCalculator`, `default_calculator`, `calculate_score`, `constraint_costs`,
    `prepare`, `CONSTRAINT_NAMES`. `st.canon` is gone.
  - The quickstart domain's top-level `st.Timeslot`, `st.Room`, `st.Lesson`, `st.Timetable`,
    `st.Solver`, `st.SolverConfig`, `st.calculate_score` → `st.quickstart.<name>`;
    `models.TimeslotModel`, `RoomModel`, `LessonModel`, `TimetableModel` (its pydantic mirror)
    → `st.quickstart.<name>`.
  - `models.SolveConfig.to_canon()` → `to_core()` (the `SolverConfig`); the old `to_core()`
    (the quickstart config) → `to_quickstart()`.
  - `convert_solution(unassigned_weight=...)` → `convert_solution(constraints=picks)`, which
    reads the weights and the partial-timetabling weight off the picks
    (`st.selection_weights(picks)`); `convert_problem` also takes a `TimetableProblemModel`.
  - `optimaru._api.solve_by_request` and `request_solve(picks=...)` are removed: no use case
    needs them now.

- **Vehicle routing: a price per meter for each vehicle.** `VehicleModel.unit_distance_cost`
  (C++ `Vehicle::unitDistanceCost`, default 1.0, not negative) multiplies that vehicle's meters in
  `travel_distance_cost`, so hired trucks can be priced per kilometer while owned vans drive for
  free. The default keeps every result as it was; the reported `driving_meters` stay meters. A
  vehicle that sets it needs `travel_distance_cost` among the picks (the defaults hold it at
  weight 0, which counts but moves no score: give it a weight).
- **Facility location: weighted and given distances.** `Consumer.distance_weight` (default 1)
  multiplies that consumer's meters in `distance_from_facility_cost` (rounded to an integer per
  consumer-facility pair, so incremental and full scores stay exact): give it a volume or trips
  per period and the cost becomes volume x distance. `FacilityLocationProblem.distances`
  (consumer-major meters, empty by default) replaces the Euclidean distance, e.g. with road
  distances; a matrix of the wrong shape or with a value outside 0..2^53 raises `ValueError`, and
  `total_distance_meters()` reads it. A weighted distance above 2^53, or weighted distances that
  can sum above it, are refused too (the score would stop being exact). Every score and solve
  from Python rebuilds the distance tables, so inputs changed after a score are the ones used. Both are in the pydantic models and kept by
  `with_initial_solution`. A `distance_weight` other than 1 needs `distance_from_facility_cost`
  in the selection (`models.parameter_uses`). Defaults score exactly as before.
- **Vehicle routing: loads picked up on the route.** A visit may name the visit of its group
  where its load is picked up (`VisitModel.picked_up_at`, `Visit.pickup_visit_index`; one of
  the visits in its `after`) instead of leaving the depot with it, so pickup-and-delivery
  orders ride beside depot deliveries, with breaks, capacity dimensions, several windows and
  every other routing input. On a plan with such a visit `vehicle_capacity_cost` and
  `vehicle_capacities_cost` hold the most a route carries at any one point instead of its
  summed demand, and the group operators' insertion scan holds the load on every leg; a plan
  without one scores and solves exactly as before. The field acts through
  those two costs (a request whose constraints leave out both is refused), and a
  `picked_up_at` outside `after` is refused. Guide: "Pickups on the route".
- **Extending, step by step.** A new guide, `docs/extending-step-by-step.md`, walks through one
  small program, `examples/extending/tutorial.cpp`: a constraint as one plain function, checked
  with `ScoreChecks::Full`, made incremental with `delta_cost()`, a global constraint made O(1) per
  change, the built-in moves reweighted and a move of its own, each step measured. It builds with
  the engine alone and runs as the `extending_tutorial` ctest; `tests/test_tutorial.py` keeps the
  guide's code equal to the program's.
- The README shows the engine's flowchart (the one on optimaru.com) and lists the steps above
  for contributors; its repository layout puts the engine in `core/optimaru/`, where it is.
- Examples: the max-cut notebook runs again. Its "no hall limit" solve left
  `partition_size_bounds_cost` out while the problem still set the size bounds, which solves refuse
  since 0.7.0; that problem now has no bounds. All 24 notebooks run on this checkout.
- Docs: settings written with their group throughout the use-case guides, counts and paths
  brought up to date (vehicle-routing guide: 21 catalog rows, several windows in the example).

## 0.12.1

**From 0.12.0.** A step's move is drawn once from one table: the built-in strategies, the use
case's own moves and the move mix, each on its share of all steps. No setting is renamed and no
default changes; seeded results change only in vehicle routing, employee scheduling and knapsack.

- **One draw picks a step's move.** The built-in strategies, the use case's own moves and the move
  mix are entries of one table (`MoveTable`, `core/optimaru/search/move_table.hpp`), drawn once per
  step by `Solver::choose_move`; before, each strategy got a draw of its own in a fixed order and
  the use case's moves had a gate of their own after them. Every number is now a share of all
  steps: a strategy's weight (`config.strategies.*_weight`) was the probability of firing given
  that the strategies before it had missed, and `config.custom_moves.share` was a share of the steps
  the strategies left. On the steps that go to the use case's moves the adaptive selector still
  picks one of them or the move mix, and their share is at most what the strategies leave
  (`share = 1`: every such step). Strategies whose weights add up to 1 or more now take every
  step, in proportion, and leave none to the move mix (before, the mix kept the product of the
  misses): keep their sum well below 1. A solve now refuses (`ValueError` in Python) a
  strategy weight, `custom_moves.share` or `acceptance.later_stage_custom_move_share` that is not
  a finite number, and weights whose sum is not; a NaN weight used to turn its strategy off
  silently, and in one draw it would spoil every entry after it. A table with nothing to choose between draws no random number, so seeded results
  are unchanged where a solve has no strategy, or one strategy and no use-case moves below share 1:
  every use case at its defaults except vehicle routing (five strategies), employee scheduling and
  knapsack (one strategy beside use-case moves at a share below 1), which were measured at 30 s
  against 0.12.0 (vehicle routing: 18 Solomon and Homberger instances, 6 seeds; the other two: every
  benchmark instance, 3 seeds) and solve as well within seed noise. `docs/how-it-solves.md` makes
  the three one step, 6. Move choice; the steps after it are now 7 to 9.

## 0.12.0

**From 0.11.0.** Vehicle routing gains several time windows per visit, driver breaks
(`vehicle_break_cost`) and extra capacity dimensions such as weight and volume
(`vehicle_capacities_cost`). Nothing is renamed or removed: a plan without the new fields is
solved as before.

- **Vehicle routing: several time windows per visit.** `VisitModel.time_windows` (`Visit.time_windows`
  on a plan): `[start, end]` pairs in time order, given instead of `min_start_time` /
  `max_end_time`. A visit is served in the first window whose end it can still meet, waiting for
  it to open; a visit that meets none is late against the last (`max_end_time_cost`).
- **Vehicle routing: driver breaks.** `VehicleModel.breaks` (`vrp.Break(earliest_start,
  latest_start, duration)` in `Vehicle.breaks`): each break goes on a leg of the route, while
  waiting at a visit when it fits there whole, otherwise before driving on, which moves the later
  arrivals, the route end and every limit on it. New hard constraint `vehicle_break_cost` (weight
  1): the minutes a break starts after its `latest_start`. `RouteSolution.breaks` reports the
  breaks each route takes (`BreakStop`: `break_index`, `start_time`, `duration`, `position`),
  `VehicleMetrics.break_seconds` their total; `Vehicle.break_start_times` and
  `Vehicle.break_positions` on a solved plan.
- **Vehicle routing: capacity dimensions.** `VehicleModel.capacities` and `VisitModel.demands`
  (`Vehicle.capacities`, `Visit.demands`): extra dimensions such as weight and volume beside
  `capacity` / `demand`. New hard constraint `vehicle_capacities_cost` (weight 1): the demand above
  each capacity, added over the dimensions. Every vehicle lists the same number of capacities.
- A plan with a visit of two windows or more, a break or a capacity dimension is scored on the
  default constraints by every entry point, as a plan with visit groups is; a plan without them is solved as before. Vehicle routing now has 21
  constraints; `vehicle_capacities_cost` and `vehicle_break_cost` are engine-only (no CP-SAT
  plugin). `models.vehicle_metrics` takes the breaks as a third argument (None reads them off the
  plan) and counts the wait for a later window in `waiting_seconds` (a break taken during the wait
  counts in `break_seconds` instead).

## 0.11.0

**From 0.10.1.** Breaking: the `SolverConfig` groups `alns_trigger` and `alns` are renamed
`perturbation` and `ruin_recreate` (a request's `solver_parameters` follows). The engine headers
moved into folders by role (`insert/`, `search/strategies/`, `search/ruin/`,
`search/perturbation/`, `search/move_mix/`). Container loading gains an opt-in shipping cost by
billed weight.

- **Breaking: `SolverConfig` groups `alns_trigger` and `alns` are now `perturbation` and
  `ruin_recreate`.** `perturbation` holds when a stalled search is kicked and how large the kick is
  (`enabled`, `unimproved_steps`, `min_ruin_fraction`, `max_ruin_fraction`, `max_ruin_count`,
  `polish_steps`); `ruin_recreate` holds what every ruin & recreate shares, the kick and the
  strategies that ruin alike (`operator_decay`, `rewards`, `selection_type`, the ruin switches such
  as `sisr_ruin` / `route_ruin` / `request_ruin`, `regret_k`, `blink_rate`, ...). A request's
  `solver_parameters` and a JSON config use the new group names; the old ones are refused. In C++,
  `AlnsTriggerSettings` and `AlnsSettings` are `PerturbationSettings` (`Settings::perturbation`) and
  `RuinRecreateSettings` (`Settings::ruin_recreate`). Measured before the rename: switching the
  kick off loses in eight use cases (school timetabling, flight crew, meeting, sports league,
  conference, task assigning, maintenance, pickup & delivery), so it stays, under its own name.
- **Engine layout, by what each part does.** The engine headers moved into folders that follow a
  solve (includes change, behaviour does not): `insert/` (what building and rebuilding a solution
  share: `placement.hpp`, one element at its best place, and `repair.hpp`, the former
  `search/ruin_recreate/greedy_repair.hpp`), `search/moves/` (the small moves only),
  `search/move_mix/` (`move_mix.hpp`, `move_draw.hpp`), `search/strategies/` (`strategies.hpp` and
  the built-in strategies: descent, ejection chain, iterated local search, granular local search,
  route elimination, ruin & recreate as a move), `search/ruin/` (the ruin operators, `pool.hpp`,
  `count.hpp`, `removal_gain.hpp`; the `_ruin` suffix is dropped) and `search/perturbation/`
  (`stagnation_kick.hpp`, the former `search/ruin_recreate/kick.hpp`).
  `search/moves/preview_evaluation.hpp` is now `solution/preview_evaluation.hpp`. A C++ caller that
  includes one of the moved headers changes the path.
- **Container loading: shipping cost by billed weight.** A new opt-in soft constraint,
  `shipping_cost` (`ShippingCost`, weight 0 by default, so every request that was valid before
  solves exactly as before): per container holding a placed item, the price in the rate table
  of its zone of its billed weight, max(placed weight + `tare_weight`, ceil(volume /
  `dim_divisor`)). The search sees it like the other per-container costs (from the shared
  decode, per container changed), so packing cartons optimises the exact freight of what is
  packed, not an estimate.
  - New inputs: container `dim_divisor` and `zone` (also on a type with a `quantity`), and the
    problem's `rate_tables`, the shape of box sizing's (`[{zone, breaks: [{max_weight,
    price}]}]`, one table per zone, breaks strictly ascending; zone None = the table for the
    containers without one). Every container's zone needs its table.
  - Above the top break: refused before the solve. A container whose billed weight could pass
    its table's top break (its dimensional weight, or the weight of the items allowed in it,
    at most its `max_weight`, plus its tare) raises `ValueError` naming the `max_weight` that
    would do. Only a load above its `max_weight` (already a `container_weight_cost`) can then
    pass it, and is priced at the top break.
  - New outputs: `billed_weight` and `shipping_cost` on every container and on every instance
    of a type (`billed_weight` when it has a `dim_divisor` or there are rate tables,
    `shipping_cost` with rate tables), and the problem's total `shipping_cost`. Compiled
    objects: `RateTable`, `RateBreak`, `Container.dim_divisor`, `zone`, `billed_weight`,
    `shipping_cost`, `ContainerLoadingProblem.rate_tables`.
  - With `shipping_cost` picked with a weight and rate tables, `SwitchContainerMove` and the
    construction's order of the empty containers compare containers by their `cost` plus the
    weighted shipping price of the load in them (a carton that costs more but bills less is a
    target); otherwise by `cost` alone, as before.
  - The parameter check asks for `shipping_cost` when `rate_tables`, a `dim_divisor` or a
    `zone` is set (a `tare_weight` with rate tables: it or `axle_load_cost`). The CP-SAT model
    and evaluator of `benchmarks/container-loading` refuse those inputs.

## 0.10.1

**From 0.10.0.** Container loading's unloading options for vehicle loads, all off by default:
items unloaded by hand, a reach policy, stop zones (the new hard constraint `stop_zone_cost`), and
the pairs left reported per container as `unloading_violations`. A request that sets none of the
new inputs solves and scores as on 0.10.0.

- **Container loading: unloading options.** New inputs for vehicle loads, all off by default (a
  request that sets none of them solves and scores exactly as before):
  - item `manual_unload`: a parcel light enough to be lifted off by hand is not counted in the
    way of an earlier stop's item it stands on;
  - the problem's `unloading_policy` (`"strict"`, the default, or `"reach"`) with
    `reach_length`: under `"reach"`, a later stop's item that lies wholly within `reach_length`
    of an earlier item's door-side face is not counted in its way;
  - the problem's `stop_zones` (`[{"unload_order": 1, "length": 1200}, ...]`, door side first;
    the last zone reaches back to the closed end), scored by the new hard constraint
    `stop_zone_cost` (the placed items that reach outside their stop's zone; the 16th of this
    use case). The decoder treats a place outside the zone like one that blocks.
  - Every container (and each of a type's `instances`) reports the pairs left as
    `unloading_violations` (`{"item", "blocks", "kind": "door" | "top"}`), the pairs
    `unloading_order_cost` counts, so a worker app can warn about them.
  The CP-SAT comparison refuses instances that set the new inputs.

## 0.10.0

**From 0.9.0.** Container loading takes the rules of real loads, every one optional and off by
default: vehicle loads in stop order (a decoder that weighs what it breaks, `StopOrderMove`,
nearby selection by stop), stacking rules and a centre of gravity limit, priorities, optional
items and group rules, allowed containers and segregation, axle loads, and container types with
a quantity (a solved model reports the copies used in the type's `instances`). Box sizing gains
two opt-in soft costs, board area and shipping cost by billed weight. The documentation site has
a version menu. A request that sets none of the new inputs solves as it did on 0.9.0, except
that container loading's vehicle loads now decode differently when items set `unload_order` or
`max_load_on_top`.

- **Container loading: container types with a quantity.** A `ContainerModel` takes `quantity`
  (1 by default, as before; n = up to n alike; None = as many as needed, by a rule of thumb), so a carton catalog or a
  fleet lists each type once; the engine gets the copies (`id#1`, `id#2`, ..., tagged with the
  type's id) and the solved model reports the used ones in the type's `instances`. A warm start
  takes `initial_instances`; `with_initial_solution` and solving a solved model go on from the
  instances. Listing copies still works.
- **Container loading: axle loads.** Container `tare_weight` and `axle_groups` (two: `id`,
  `position` from the closed end, `max_load`, optional `empty_load`), the loads by the lever rule
  at departure and after each stop's items are unloaded, scored by the new hard constraint
  `axle_load_cost` (the worst stage's excess) and reported per container as `axle_loads`.
- **Container loading: allowed containers and segregation.** Container `tags` and item
  `allowed_containers` (ids or tags; [] = any, the decoder's: an item finds no place elsewhere),
  and item `segregation_class` with the problem's `segregation_rules` (`{"a", "b", "distance"}`:
  not in one container, or at least `distance` apart in the floor plane), scored by the new hard
  constraint `segregation_cost`. The decoder steers away from places closer than a distance; the
  construction tries only the allowed containers.
- **Container loading: priorities, optional items and group rules.** New inputs, off by default:
  item `priority` (1 to 1,000,000, default 1: an unplaced item counts its priority in
  `unplaced_item_cost`), item `optional` (left out at a soft cost, the new `optional_item_cost`,
  its weight out of the load; the decoder leaves it out where it would take the placed weight
  over `max_weight`), and the problem's `group_rules` (`{"id", "all_or_none",
  "single_container"}`), scored by the new hard globals `incomplete_group_cost` and
  `single_container_cost`. The construction loads optional items after the others and higher
  priorities first.
- **Box sizing: board area and shipping cost by billed weight.** Two opt-in soft costs, both at
  weight 0 by default, so every request that was valid before solves exactly as before:
  - `board_area_cost` (`BoardAreaCost`): per box, `quantity x 2 (lw + lh + wh)`, the board of
    the boxes shipped.
  - `shipping_cost` (`ShippingCost`): per box, `quantity x` the price of a shipment's billed
    weight in the rate table of its zone. New input fields: box `dim_divisor` (a parcel in the
    box bills at least `ceil(box volume / dim_divisor)`), parcel `zone`, and the problem's
    `rate_tables` (one per zone: `zone`, and `breaks` of `max_weight` and `price`). The
    parameter check asks for `shipping_cost` in the selection when any of them is set.
  - New outputs: `board_area` and `shipping_cost` on the problem, `billed_weight` and
    `shipping_cost` on every box (where weight is billed). Compiled objects: `RateTable`,
    `RateBreak`, `Box.dim_divisor`, `Parcel.zone`, `BoxSizingProblem.rate_tables`,
    `board_area()`, `billed_weight_per_box()`, `shipping_cost_per_box()`.
  - The construction and the moves price the sizes with the picked weights of both. A shipping
    price depends on the parcel, so with a weight on `shipping_cost` the parcels that pay alike
    in every box form a group with its own order of the boxes.
  - The CP-SAT model of `benchmarks/box-sizing` takes `board_area_weight` and `shipping_weight`.
  - At the default weights the 20 benchmark instances give the published results, and
    step-limited solves take the same steps as before on both paths. On the same instances,
    billed (three zones, ten breaks), the search at 2 s ties CP-SAT's 30 s result (same
    objective, 4 workers) on 10 and 11 of 20 instances for two weightings and is ahead on the
    others; the plan of the least air pays up to 6.8% more freight (1.6% on average) than the
    plan the shipping cost picks. A shipping weight costs 8% to 29% of the steps per second.
- **Documentation by version.** The documentation site has a version menu: `latest/` (the newest
  release), `dev/` (`main`) and one copy per release minor since 0.4, each linking to repository files
  at its own tag. The old addresses redirect to `latest/`.
- **Container loading: stacking rules and a centre of gravity limit.** New inputs, all off by
  default (a request that sets none of them solves exactly as before):
  - item `bottom_only` (only on the floor) and container `max_stack_height` (how high the load
    may reach): the decoder's, no cost needed;
  - item `max_stack_layers` (at most this many items in a column through it), item
    `stack_group` and the problem's `stacking_rules` (`{"top": ..., "bottom": ...}`: the top
    group may not stand on the bottom one), scored by the new hard constraint
    `stacking_rule_cost` (pairs against a rule plus layers above a limit); the decoder steers
    away from places that break them, as it does for load limits;
  - container `max_offset_length` / `max_offset_width` (how far the load's centre of gravity
    may lie from the centre, as a share of half the length or width), scored by the new hard
    constraint `balance_limit_cost` (whole percent of the half size beyond the limit).
  Both constraints are scoped (`constraint_costs()` names their `units`), so a problem that
  does not use them pays nothing for them per move. The construction loads `bottom_only`
  items first, and it, `EmptyContainerMove` and `RepackPairMove` keep the stacking rules as
  they keep the load limits. The CP-SAT comparison refuses instances that set the new inputs.

- **Container loading: the decoder weighs what it breaks, and a stop fills its depth first.**
  - When every place left for an item breaks an unloading order, a load limit or a stacking
    rule, the decoder no longer takes the first one whatever it costs: it weighs the first place
    that only blocks (the pairs it adds), the first that breaks a stacking limit (the weight
    over each `max_load_on_top`, a rule, layer limit or segregation distance, and its pairs) and
    leaving the item out (its `priority` times `unplaced_item_cost`'s weight, or
    `optional_item_cost`'s for an `optional` item), by the weights of the solve's constraints, and takes the cheapest (of equal costs, placing
    wins). At the default weights an item now stays out rather than block two earlier items or
    put more than one unit of weight over a `max_load_on_top`; with a warehouse system's weights (an
    unplaced item 1,000, a pair 10, 1 per gram) it still blocks up to 100 pairs, or overloads by
    up to 1 kg, rather than stay out; an optional item stays out rather than break anything hard.
    The weights are those of the last solve, kept on the
    problem for `calculate_score` (the defaults on a problem never solved).
  - An item with an `unload_order` prefers, of the places that break nothing, one within the
    depth its stop's items already reach, so a stop fills the cross-section it has started
    before it goes deeper.
  - Faster decoding of vehicle loads and stacking limits: the unloading-order check looks only
    at the boxes of the cells that can block (each cell knows the lowest and highest stop of
    its boxes), and the loads passed down to limited boxes are added as each box is placed
    (and replayed in placement order when a decode resumes) instead of recomputed for every
    box.

  On the generated trucks of `container-loading-vehicle-loads` (one thread, 30 s), the share
  that meets every constraint is unchanged at the default weights (14 of 48 trucks over six
  seeds) and about the same at a warehouse system's (15 → 13 of 48), but what is left is much
  less: at the default weights no stacking excess and at most a few pairs remain (#174 left
  up to 548 pairs per truck), and the unplaced boxes on the 250- and 300-box catalog trucks
  and the 20-stop cut trucks fall from 10.8/48.0/50.7 to 7.0/36.7/17.3 per truck; at the warehouse weights the unplaced boxes there fall by
  40–75%. The 15-stop catalog trucks reach hard 0 within 0.2 s where they took up to 5 s.
  Loads without unloading orders, limits or rules are decoded exactly as before (the
  benchmarks give the same results at the same speed). The demo with stacking limits runs at
  34,000 steps per second as with #174; 0.9.0 ran it at 46,000 (the decoder now looks past
  places that would overload a box). The decoder's weights are not part of the JSON model: a
  model solved under other constraints is placed again as that solve placed it by a solve of no
  steps with the same constraints.

- **Container loading: vehicle loads in stop order.** A cargo space with items for many stops
  often came back with hundreds of unloading-order pairs left. Four changes:
  - The decoder judges a place by what it would break when items set `unload_order` or
    `max_load_on_top`: an item goes to the first point where it stands in no earlier stop's way,
    has no later stop in its own way and overloads no item below it (its weight passed down
    through what it stands on); failing that, to the first point that only breaks an order or a
    limit, weighed against leaving the item out (the entry above). An item with an `unload_order` takes the
    shallowest orientation along the length first, so a stop builds a thin wall. Without orders
    and load limits the decoder places every item where it did.
  - A new move, `StopOrderMove` (`custom_moves.stop_order`, on by default when at least two
    items set `unload_order`, also for a single container): a loading order put back in stop blocks, latest
    stop first, with one change inside one stop's block.
  - Nearby selection by stop (`selection.nearby_probability`, 0.8, and `selection.nearby_size`,
    20, only when at least half the items have an unloading order): the move mix moves an item next to items of its own and the
    neighbouring stops, and a ruin-and-recreate kick tries only those places instead of every
    place of the list.
  - A faster decode for every use: the placed boxes are indexed along the length and by the height
    of their tops, and every free corner keeps how far the room reaches from it, so most corners
    are ruled out without a scan.

  On generated trucks of 10 to 25 stops and 110 to 300 boxes (one thread, three seeds per row,
  `container-loading-vehicle-loads`), the trucks that met every order and limit after 30 s went
  from none of 24 to 8 of 24, at the default weights and at the weights a warehouse system sends,
  and the pairs left at the default weights (the mean of three seeds per kind of truck) from
  151–1,729 to 0–255. Loads without unloading orders or stacking limits are decoded exactly as
  before (the benchmarks give the same results), at about the same speed, and twice as fast with
  hundreds of items per container. With stacking limits the decode now also keeps weight off
  them where it can. The guide's "How good, how fast" has the numbers.

## 0.9.0

**From 0.8.0.** Two new use cases, box sizing (`optimaru.box_sizing`, the 23rd) and container
loading (`optimaru.container_loading`, the 24th), and order picking on any warehouse layout (a
grid of any size, or named locations with a distance table). **Breaking:** some public names of
order picking (`OrderPickingSolution` takes a `warehouse`, `calculate_distance` a third argument,
`LocationModel.column` is a string; C++ `op::Warehouse` is an object), several C++ header moves
(`model/` is `solution/`, no umbrella header, `accept/` and `select/` back at the top,
`LocalSearch` is `Solver::run`), and every random draw now goes through the engine's own
functions, so a seeded solve gives a different (equally good) result from 0.8.0's, and the same
draws on every platform.

- **New use case: container loading (`optimaru.container_loading`).** Three-dimensional loading
  of boxes into containers: pallets and rack bays, a vehicle's cargo space in the order of its
  stops, an order's items into the cheapest cartons of a catalog. It is the 24th use case, and the
  first whose decision is not what the answer shows: every container has a loading order (the
  sequence shape), and a placement decoder derives where each item stands from it (extreme
  points; an item goes to the first corner, from the closed end, then up, then across, that takes
  it inside the walls, clear of the others and with `min_support_ratio` of its base supported).
  Eight constraints: `unplaced_item_cost`, `container_weight_cost`, `stacking_load_cost` and
  `unloading_order_cost` (hard), `used_container_cost` and `group_split_cost` (soft), and the
  opt-in `used_length_cost` and `load_balance_cost` (soft, weight 0). Items carry `rotations`
  (`all`, `upright`, `fixed`), `max_load_on_top`, `unload_order` and `group`; containers
  `max_weight` and `cost`. The constraints share one decode per container and list, and a list
  is decoded again only from where it changes. Search: first fit decreasing by decode, the
  sequence moves, `EmptyContainerMove`, `RepackPairMove` and `SwitchContainerMove`
  (`custom_moves.empty_container`, `custom_moves.empty_container_candidates`,
  `custom_moves.repack`, `custom_moves.switch_container`). The JSON model is
  `models.ContainerLoadingRequest` / `ContainerLoadingProblemModel` (API slug
  `container-loading`); the guide is `docs/use-cases/container-loading/`, the notebook
  `examples/container-loading.ipynb`. `benchmarks/container-loading` compares it, on instances
  whose fewest containers is known, with a CP-SAT model that places items freely; that model is
  kept in the benchmark project, and both answers are scored from where the items stand.
- **Engine: one ruin-count helper.** `clamp_ruin_count` in `search/ruin/count.hpp`
  now draws the ruin count of the destroy-repair move and the iterated local search;
  `kick_ruin_count` moved there from `kick.hpp`, which still includes it. Seeded results unchanged.
- **New use case: box sizing (`optimaru.box_sizing`), the 23rd.** Which box sizes should a
  warehouse stock? Every parcel (the packed content of one shipment, by its bounding size, with
  the number of shipments that had it) ships in one of the candidate boxes, at most
  `max_box_types` distinct boxes are in use, and the least air is shipped. A parcel fits a box
  when its sorted sides are each at most the box's (any rotation), and when it is not heavier
  than the box's `max_weight`. Six constraints: `parcel_fit_cost`, `box_weight_cost` and
  `box_type_limit_cost` (hard), `void_volume_cost` and `box_cost` (soft), and `box_type_cost`
  (soft, weight 0: picked with a weight, it is the fixed cost of stocking one more size). A box
  can be `required` (already stocked: it counts as in use), a parcel that fits no candidate is
  refused by name, and the solved model carries `box_types_used`, `void_volume`, `fill_ratio`
  and the shipments per box. The search works on the set of sizes: a greedy construction
  (`time_limit_seconds=0` returns it), the moves `CloseBoxMove`, `OpenBoxMove` and
  `SwapBoxMove` (`custom_moves.close_box`, `open_box`, `swap_box`), and late acceptance that
  starts over from just below its best when it stalls (`acceptance.reheat`). On the API the
  use case is `box-sizing`. With it come the guide (`docs/use-cases/box-sizing/`), the notebook
  `examples/box-sizing.ipynb`, and `benchmarks/box-sizing`, whose CP-SAT model lives in that
  directory (`box_sizing_cpsat.model`) and which does not install external-solver.
- **Order picking on any warehouse layout.** The layout was one fixed grid (columns A..E, shelving
  rows 1..3, rows 0..10 on a side); it is now input, in one of two kinds, and a request or solution
  without either solves exactly as before (same seeded results).
  - A grid of any size: `warehouse` on `OrderPickingRequest` (`WarehouseModel`: `column_count` 5,
    `shelving_row_count` 3, `shelving_width` 2, `shelving_height` 10, `shelving_padding` 3, whole
    meters), `op.Warehouse(...)` on the compiled side. A location's `column` is written as
    spreadsheet columns are (`A`..`Z`, `AA`, ... `ZZZ`).
  - Named locations with a walking-distance table, for a building that is no such grid:
    `locations` (ids) and `distances` (`{from: {to: meters}}`) on the request, where the
    `location` of a trolley or an order item is then an id; `op.Warehouse.from_distances(ids,
    table)` and `warehouse.location(id)` on the compiled side (a location belongs to the
    warehouse that made it: a solution of another one refuses it). The table may be asymmetric, a pair
    given one way only is as long the other way, and a pair given neither way is refused. At
    most 2048 locations in a request, 4096 in a compiled `Warehouse`.
  - One request uses one kind; mixing them is refused. `OrderPickingSolution` takes a fourth
    argument, `warehouse`, and has the property of that name; `calculate_distance` takes a third.
    `PickStop.location` is a `LocationModel` or an id, as the request gave it.
  - A solve reads its distances from one location-to-location table for both kinds instead of
    computing each one (a grid: up to 2048 distinct locations in use; parallel starts share
    it), which makes the default
    layout faster: about 1.1x the steps per second on the demo and 1.4x on the demo at four
    times the size, same results.
  - `WarehouseLocation(column, shelving_row, side, row)` no longer checks its numbers against the
    default grid (it cannot know the warehouse): a location outside the grid is refused by
    `OrderPickingSolution(...)`, by `solve` and by what measures (`calculate_score`,
    `distance_to_travel`, `constraint_costs`, `calculate_distance`), with a `ValueError` naming
    the trolley or pick task. `LocationModel.column` is a string of 1 to 3 capital letters instead of a literal
    `A`..`E`, and `shelving_row` and `row` have no upper bound of their own: the request checks
    them against its grid.
  - **Breaking (C++):** `op::Warehouse` is an object (`OrderPickingSolution::warehouse`) and no
    longer a set of constants (`Warehouse::COLUMN_COUNT` is `Warehouse::DEFAULT_COLUMN_COUNT`,
    and so on); `calculateDistance(warehouse, start, end)` measures in a layout, the two-argument
    form in the default grid; `calculateDistanceToTravel` returns `std::int64_t`. New:
    `op/model/layout.hpp` (`makeGridWarehouse`, `makeNamedWarehouse`, `checkLayout`,
    `ActiveDistances`).
  - On the optimaru API, a request that gives no layout is sent as before (it dumps without the
    three new fields). One that gives a layout is refused (422, unknown field) by an API that
    runs an earlier optimaru, until that API follows.
  - The CP-SAT reference (external-solver) knows the default grid only, so the comparison in
    `benchmarks/order-picking` stays on it and another layout is engine-only for now.
- **Breaking (C++): the engine's `model/` is `solution/`.** `core/optimaru/model/` held how the
  engine reads and writes a use case's solution (`SolutionTraits`, `Editor`, `ElementIndex`,
  `SolutionSnapshot`, `Neighborhoods`), not a problem model, so it is
  `core/optimaru/solution/` now: `#include "optimaru/solution/editor.hpp"` and so on, with
  `OPTIMARU_SOLUTION_*` include guards. A use case's own `model/` (its domain and demo data)
  keeps its name. Nothing changes in the Python package or in what the solvers do.
- **Source layout: one file per stop criterion; a use case's own.** `stop/` holds each
  built-in criterion in a file of its own: `max_runtime.hpp` (`MaxRuntime`),
  `no_improvement_time.hpp`, `max_steps.hpp`, `no_improvement_steps.hpp`, `target_score.hpp`
  and `stop_requested.hpp`, all reading the `StopState` of `stop_state.hpp`.
  `StopCondition` assembles them from `Limits` in the order it always checked, still samples
  the clock in batches, and takes the time fraction or the step fraction, whichever is
  further, along with the progress of any added criterion, as the progress of the solve. `Solver::add_stop_criterion` adds a `StopCriterion`
  (`stop/stop_criterion.hpp`) of the use case's own, asked after the built-in ones, made fresh
  for every solve and every start of a multi-start run. Every seeded solve gives the same
  result as before. `StopCondition` can no longer be copied (it may own added criteria).
- **Source layout: one file per construction heuristic; a use case's own construction.**
  `construct/first_fit.hpp` (assignment shape: first fit, first fit decreasing with a
  difficulty order) and `construct/cheapest_insertion.hpp` (sequence shape) hold the two
  heuristics, `construct/initialization_order.hpp` the order they share, and
  `construct/construction.hpp` keeps `Construction<Solution>::run`, which picks by shape, and
  `nothing_placed`. `Solver::set_construction` registers a construction in place of the
  built-in one, for every start of a multi-start run; it gets the solve's seed (each start's
  own) to draw with. The built-in construction is unchanged:
  every seeded solve gives the same result. **Breaking (C++):** `Construction<Solution>::
  place_best_value`, `place_cheapest_insertion_full_scan` and `initialization_order` are free
  functions (`optimaru::place_best_value`, ...).
- **The random draws are the same on every platform; every seeded result changes once.** The
  engine and the use cases drew through the `std::` distributions and `std::shuffle`, which
  libstdc++ (the Linux wheels, the API) and libc++ (the macOS wheels) implement differently, so
  the same seed and step limit could end differently on each, and the API's result could differ
  from a local solve on a Mac. Every draw now goes through `core/optimaru/utils/random.hpp`
  (`random_index`, `random_int`, `random_unit`, `random_real`, `random_bool`, `random_normal`,
  `random_shuffle`), written out by hand; `tests/test_layout.py` keeps the `std::` ones out and
  the engine test pins their first outputs. Floating-point arithmetic on top of the draws
  (`std::exp` in simulated annealing, fused multiply-adds) can still differ in the last bit
  between architectures. `random_index` of an empty range is 0, as `PortableRandom::next_int`'s
  was, instead of a division by zero.
  Five calls that drew twice in their arguments, whose order is the compiler's, draw in two
  statements: the meeting-scheduling room pick, and demo data (vehicle routing, pickup and
  delivery, employee scheduling, flight crew). The search is the same; its random numbers are
  not, so a seeded solve gives a different (equally good) result from 0.8.0's, and the vehicle
  routing and pickup-delivery demo instances are other instances. The engine tests that
  checked one seed for something about half the seeds reach (LNS from a local optimum, kicks
  from a warm start) now count over ten seeds, and the vehicle-routing ALNS check over ten.
- **Breaking (C++):** `movable_entity`, `apply_change` and `apply_swap` take no distribution
  argument.
- **Source layout: one file per move.** The ordinary moves of the move mix each have a file in
  `search/moves/`: `change.hpp`, `swap.hpp` (assignment shape), `relocate.hpp`,
  `element_swap.hpp`, `two_opt.hpp`, `or_opt.hpp`, `two_opt_star.hpp` and
  `cross_exchange.hpp` (sequence shape). `move_mix.hpp` keeps `MoveMixSampler`, which draws
  among them by weight, and `move_draw.hpp` holds what they draw with (`SampledMove`, the
  nearby pick). The granular descent of iterated local search, `GranularLocalSearch`, moves to
  `search/strategies/granular_local_search.hpp`. The draws are the same in the same order, so
  every seeded solve gives the same result; `move_mix.hpp` and `iterated_local_search.hpp`
  still include what they used to provide. Nothing changes in the Python package.
- **Breaking (C++): `utils/` holds what the engine's folders share.** `portable_random.hpp`
  moves to `core/optimaru/utils/random.hpp` and `worker_threads.hpp` to
  `core/optimaru/utils/worker_threads.hpp`; the include guards follow
  (`OPTIMARU_UTILS_RANDOM_HPP`, `OPTIMARU_UTILS_WORKER_THREADS_HPP`). The top of
  `core/optimaru/` keeps the solver, its settings and its config. Nothing changes in the
  Python package or in what the solvers do.
- **Breaking (C++): no umbrella header.** `core/optimaru/optimaru.hpp` is gone. It included a
  dozen engine headers for convenience, but only employee scheduling's bindings and the engine
  test used it; every other use case includes the headers it needs, and those two now do too.
  C++ that included it includes `"optimaru/solver.hpp"`, `"optimaru/settings.hpp"` and the
  others it uses. The directory map it carried is the engine tree in `README.md`. Nothing
  changes in the Python package or in what the solvers do.
- **Breaking (C++): `accept/` and `select/` are folders of the engine again.** The acceptance
  rules and the adaptive operator selection are not operators the step loop draws: they decide
  whether it keeps a move and which operator it draws next, for moves and ruin-and-recreate
  alike. They move out of `search/` to `core/optimaru/accept/` and `core/optimaru/select/`;
  `search/` keeps the operators (`operators.hpp`, `strategies.hpp`, `moves/`,
  `ruin_recreate/`). C++ that includes them follows the paths (`"optimaru/accept/acceptors.hpp"`,
  `"optimaru/select/schemes.hpp"`), and the include guards are `OPTIMARU_ACCEPT_*` and
  `OPTIMARU_SELECT_*`. Bin packing's own acceptor moves the same way, to `bp/accept/`. Nothing
  changes in the Python package or in what the solvers do.
- **Breaking (C++): the step loop is the solver's.** `optimaru::LocalSearch` and
  `search/local_search.hpp` are gone. What the class ran was never one local search: it is the
  whole iteration of a solve (choose a move, score it, ask the acceptor, tell the selectors, and
  kick or start the next late-acceptance stage on a stall), so it is now `Solver::run`, in
  `solver.hpp`, and it holds no move. What the header carried beside the loop moved to the folder
  it belongs to: the ordinary moves to `search/move_mix/move_mix.hpp` (`MoveMixSampler`), the
  stagnation kick to `search/perturbation/stagnation_kick.hpp` (`StagnationKick`), the ruin operators of a
  solve and their adaptive selection to `search/ruin/pool.hpp` (`RuinPool`), the
  built-in strategies and the draw among them to `search/strategies/strategies.hpp` (`BuiltinStrategies`),
  the acceptor factory to `accept/acceptors.hpp` (`make_acceptor`) and the outcome of a
  candidate to `select/scheme.hpp` (`classify_outcome`). `Solver`'s public interface is
  unchanged, and so is every solve: the same seed and step limit give the same result. Nothing
  changes in the Python package.
- **Fix: a kick on a single entity or element.** With one entity (or one element) and kicks on,
  the number to ruin was clamped between 1 and `n - 1 = 0`, bounds `std::clamp` does not allow.
  What came out depended on the standard library: 0 on the Linux wheels (libstdc++), a kick that
  ruined nothing, and 1 on the macOS ones (libc++). Both now ruin one, so a seeded solve of a
  single entity or element with kicks on can end differently on Linux. The same went for C++
  callers that set `alns.max_ruin_count` below 1 (Python refuses that): libstdc++ handed the
  value itself to the ruin operators, a negative count; it is now 1.
- **Docs: how a solve runs, in the code.** `docs/how-it-solves.md` follows `Solver::run` step by
  step, in the order of the flowchart on optimaru.com, with the file, the settings and the way to
  extend each step; `Solver::run` marks the steps. Issue templates (a move or constraint idea, a
  bug) and a pull request template.

## 0.8.0

**From 0.7.0. Breaking:** the settings of a `SolverConfig` are grouped by the stage of the solve
they act in (`config.stop.time_limit_seconds`, `config.alns.min_ruin_fraction`,
`config.moves.change_weight`, ...), and so are a request's `solver_parameters` and the API's
`config` (`{"alns": {"min_ruin_fraction": 0.05}}`); a flat name is refused with its new place.
The C++ `optimaru::Settings` has the same groups. The search itself is unchanged: every use
case's seeded results are the same as 0.7.0's.

- **Breaking (C++): the engine's `Settings` has the same groups.** `optimaru::Settings` is laid
  out like the Python `SolverConfig`: `construction`, `stop` (was `limits`), `alns_trigger`
  (the kick's `enabled` and `unimproved_step_trigger`), `strategies` (the built-in strategies'
  weights and knobs, and `ruin_recreate_weight` / `ruin_recreate_max_ruin`, which were
  `ruin_recreate.as_move_*`), `custom_moves` (`share`, was `search.custom_move_probability`),
  `moves`, `selection` (`nearby`, `entity_hint`, `value_hint`), `acceptance`, `alns` (the rest of
  `search.ruin_recreate`), `run` (`seed`, `score_checks`, `parallel_starts`, `on_new_best`), and
  `unassigned_list`. `SearchSettings` and `RuinRecreateSettings` are gone. A use case's
  `Solver::Config` is unchanged. Nothing changes in a solve: every use case's seeded results are
  the same.
- **Breaking: `SolverConfig` settings are grouped by stage of the solve.** Every setting moved
  under one of `construction`, `stop`, `cost`, `alns_trigger`, `strategies`, `custom_moves`,
  `moves`, `selection`, `acceptance`, `alns` and `run`, in the order a solve meets them, and
  lost the prefix its group now says: `config.spent_limit_seconds` is
  `config.stop.time_limit_seconds`, `config.ruin_recreate_min_ruin_fraction` is
  `config.alns.min_ruin_fraction`, `config.change_move_weight` is `config.moves.change_weight`,
  `config.acceptor_type` is `config.acceptance.rule`. `optimaru._config.FIELDS` is the one table
  of the moves. A flat name raises `AttributeError` naming its new place, and a compiled
  setter's error names the grouped setting. `SolverConfig(stop={"time_limit_seconds": 10})` sets
  whole groups; `config.to_dict()` reads them. A request's `solver_parameters` and the API's
  `config` take settings by group (`{"alns": {"min_ruin_fraction": 0.05}}`); a flat key is
  refused with its new place. The JSON mirrors (`models.SolveConfig`, employee scheduling's
  `SolverSettings` and its `portfolio`) have the same groups; school timetabling's `weights`
  setting is `cost.weights`. Employee scheduling's `no_improvement_limit_seconds` and
  `no_improvement_step_count_limit`, old names of `stop.unimproved_time_limit_seconds` and
  `stop.unimproved_step_limit`, are gone. The solve keywords (`time_limit_seconds`,
  `random_seed`, `parallel_solver_count`, ...) and the C++ `Solver::Config` fields are unchanged.
- **Benchmarks: every table measured again, on one machine.** All 29 published data sets were run
  again on 2026-11-23/24 on the Apple M4 Max Mac the other tables came from, on optimaru 0.6.0,
  which searches as 0.7.0 does (the pickup-delivery CP-SAT rows on the model the benchmark now
  carries, with #144's horizon). The two VRPTW tables, school timetabling's track-1 table and the
  `ruin_recreate_as_move_weight` A/B runs in the meeting and conference scheduling guides came from
  a 4-core cloud machine before and now come from the Mac too, so no table or guide names another
  machine. `benchmarks/README.md` says how far the numbers repeated against the tables they
  replace.

## 0.7.0

**From 0.6.1. Breaking:** a request that sets a field which acts only through a cost, while its
constraints leave that cost out, is now refused with `ValueError` instead of solved as if the
field were not there; default selections are unaffected except employee scheduling's
`desired_shifts`. Routing profiles gain forbidden and preferred jobs (technician skills) and may
share travel (`same_travel_as`). The engine's C++ moved to `core/` and local search to `search/`;
nothing changes in the installed package's import paths.

- **Breaking: a parameter needs its cost.** A request that sets a field which acts only through a
  cost (a vehicle's `max_end_time`, a visit's `max_end_time`, a worker's `unavailable_dates`, a
  knapsack's `mandatory_items`, ...) while its constraints leave every such cost out is refused
  with `ValueError`, naming the field, where it is set and the costs to add; before, the solve
  ignored the field without a word. The effective selection counts (the defaults when
  `constraints` is None, a pick at weight 0 included). It is checked where the input is the JSON
  model (`solve_request`, `solve(model)`); compiled problems are solved as given. With an API key
  set, the request is sent as it is (school timetabling also checks before sending), and the
  refusal comes from the server once it runs this release. Default selections are unaffected
  (they hold every cost, pickup-delivery's opt-in `squared_order_age_cost` at weight 0, so
  `order_time` still needs that cost weighted to act), except employee scheduling's
  `desired_shifts`, whose `desired_shift_cost` is not among the defaults: a request that sets it
  now has to pick that cost. Each use case's
  `models.parameter_uses(model)` lists what an input sets, and docs/use-cases/README.md
  ("Parameters and their costs") has the table for all 22 use cases.
- **Routing: forbidden and preferred jobs per travel profile.** A vehicle routing
  `TravelProfile` lists the visits its vehicles may not serve (`forbidden_visits`) and those they
  are preferred for (`preferred_visits`); a pickup-delivery one does the same by request id
  (`forbidden_requests`, `preferred_requests`, both stops of a request kept together). Two new
  constraints in each use case score them: `profile_forbidden_visit_cost` /
  `profile_forbidden_request_cost` (hard, weight 1000, one unit per visit or per stop), which is
  always on: a constraint list that leaves it out, or picks it soft or at weight 0, still gets
  it hard at its defaults; and
  `profile_preferred_visit_cost` (soft, weight 600 per visit) / `profile_preferred_request_cost`
  (soft, weight 300 per stop), about ten minutes of driving for one job, which a request with
  preferred jobs on a profile some vehicle drives on must list (`ValueError` otherwise; a
  profile no vehicle drives on prefers nothing). A plan with such lists is scored on the
  default constraints, as one with groups is, on the constraint assembly, which takes fewer steps
  per second than the core path; the group operators and the pickup-delivery
  request operators never place a job on a vehicle that forbids it, and a job no vehicle may take
  stays unassigned. Unknown ids, an id twice in a list and an id both forbidden and preferred
  are refused, and so is a pickup-delivery request required on, or pinned to, a vehicle whose
  profile forbids it. The compiled plans take the lists as `ProfileVisits` / `ProfileRequests`
  entries (`profile_visits=` / `profile_requests=`), named per vehicle by
  `profile_visits_index` / `profile_requests_index`. On a plan without lists the search is the
  one it was. Engine-only: the CP-SAT reference has no plugin for them.
- **Routing: a profile may drive as another one does.** `TravelProfile.same_travel_as` names
  another profile whose `durations`, `distances` and `missing_value` this one uses, so profiles
  that differ only in their job lists (one per technician skill set, say) share one set of
  travel dicts. Profiles that drive alike share one matrix in the engine, and so do all the
  profiles that give no travel (straight lines), where each had a copy before: on a compiled plan
  such profiles now share one `Vehicle.profile_index`.
- **The engine's C++ moves to `core/`.** The header-only engine lives in `core/optimaru/` at the top
  of the repository instead of `optimaru/cpp/optimaru/`, so `optimaru/` holds the Python package and
  its use cases. Includes stay `#include "optimaru/..."`, and nothing changes in the installed
  package or its import paths; a build from source reads the headers from the new place.
- **Benchmarks: the pickup-delivery CP-SAT lane runs again.** Since 0.6 the lane failed: it solved
  with external-solver v0.3.0's pickup-delivery model, which reads the 0.5 input, and that library
  is frozen. The model is now kept in the benchmark (`benchmarks/pickup-delivery/cpsat`,
  `pickup_delivery_cpsat.model`), ported to depots, `start_depot` / `end_depot` and travel
  profiles, with a `travel_distance_cost` plugin; the expected-failure mark is gone, and its parity
  tests (external-solver v0.3.0's, ported, plus `tests/test_model.py` for depots and profiles) check
  it against the engine.
- **Source layout: the parts of local search live under `search/`.** In the engine,
  `core/optimaru/` keeps `search/local_search.hpp` and `search/operators.hpp` and now also
  holds what the step loop draws on: `search/moves/`, `search/ruin_recreate/`, `search/accept/`
  and `search/select/`, which were folders of their own next to `search/`. `construct/`, `stop/`,
  `score/` and `model/` stay where they were. A use case files its own moves and acceptors the
  same way: `<ns>/search/moves/` and `<ns>/search/accept/` (bin packing, knapsack,
  pickup-delivery, project job scheduling, school timetabling, semiconductor scheduling and
  vehicle routing have them). Nothing changes in the Python package or in what the solvers do; C++
  that includes these headers follows the new paths (`"optimaru/moves/list_move.hpp"` is now
  `"optimaru/search/moves/list_move.hpp"`, `"vrp/moves/group_moves.hpp"` is
  `"vrp/search/moves/group_moves.hpp"`).

## 0.6.1

**From 0.6.0.** School timetabling solves on the optimaru API like every other use case once an
API key is set, and its request takes a minimal starting solution. Nothing changes for a solve on
this machine; the routing notebooks follow the 0.6 input, and the docs site carries the optimaru
mark.

- **School timetabling solves on the optimaru API too.** With an API key set, `solve_request`
  sends its `TimetableRequest` to `POST /api/use-cases/school-timetabling/solve/jobs`, as the
  other request use cases do, and `solve(problem_dict, ...)` is sent as that request (the
  keywords, and `config` as the request's fields and `solver_parameters`) and returns the
  dict a local solve returns. Until now both solved on this machine with a `RuntimeWarning`.
  A `constraints=` selection travels as its picks whether it is specs, names or an
  `Assembly`; `on_new_best` is refused, as everywhere. `_api.local_solve` is gone: every use
  case is served.
- **School timetabling: `TimetableRequest.initial_solution` takes a minimal start.** Besides a
  whole `TimetableResultModel`, it takes `{"lessons": [...]}` whose lessons carry only a
  `course_id` and a `slot`, ignoring keys it does not know (`StartingSolutionModel`), as
  `solve(initial_solution=...)` always did. A server on this release accepts such a start in
  `request.initial_solution`.
- **Docs site: the optimaru mark.** The engine docs (GitHub Pages and optimaru.com/engine-docs/)
  show the optimaru mark as their favicon and header icon, on a plain white or black header with
  optimaru's green as the accent.
- **Routing notebooks on the 0.6 input.** `examples/vehicle-routing.ipynb` and
  `examples/pickup-delivery.ipynb` build their vehicles from depots (`start_location_index` /
  `end_location_index` in the compiled layer, `DepotModel` with `start_depot` / `end_depot` in
  the JSON models), explain travel profiles where they explained the driving matrix, print
  kilometers next to driving hours, and ask for optimaru 0.6.0 or later. Saved with outputs from
  0.6.0, they print and draw the same routes, scores and charts as on 0.5.1.

## 0.6.0

**From 0.5.2.** One breaking change: vehicle routing and pickup-delivery take depots, a start and
an end depot per vehicle, and travel profiles keyed by id in place of `return_to_depot` and one
driving matrix, so input written for 0.5 is refused (see the first entry). Nothing else changes
the package's input or results: `solve_request` no longer needs the package to be spelled
`optimaru`, the C++ sources moved into one tree per use case, and the benchmarks gain time-window
series for vehicle routing.

- **Vehicle routing and pickup-delivery: depots, start and end depots, travel profiles (breaking).**
  The input names its depots (`depots`, a list of `DepotModel` with an `id` and a `location`), and a
  vehicle names where its route starts (`start_depot`) and where it ends (`end_depot`, its start
  depot or another). Without an `end_depot` the route is open, as before without
  `return_to_depot`. `VehicleModel.depot` (vehicle routing), `VehicleModel.home` (pickup-delivery),
  `return_to_depot` and the input's `driving_seconds` matrix are gone; old input is refused. Driving
  comes from travel profiles: `profiles` maps a name to a `TravelProfile`
  whose `durations` (seconds) and `distances` (meters) are dicts keyed by depot and stop ids,
  `{from_id: {to_id: value}}`, and `VehicleModel.profile` picks one (`"default"` unless set). A pair
  the dicts leave out costs the profile's `missing_value`, 10,000,000 by default
  (`MISSING_TRAVEL_VALUE`); a profile without one of the dicts, and every vehicle when `profiles` is
  empty, drives straight lines between the coordinates (haversine meters, at 50 km/h for the
  seconds); an empty dict is refused, since it would make every pair missing. `to_plan` turns the
  dicts into one square matrix per profile over the depots, then the stops: for 1,000 places with
  both dicts given, 0.11 s to parse and validate 40 MB of JSON and 0.06 s to build the matrices on
  an M4 Max, so the JSON stays keyed by id. A new opt-in constraint,
  `travel_distance_cost` (soft, weight 0), prices the meters (its previews walk the candidate
  route, where `travel_time_cost` answers from prefix sums); the solutions report
  `total_driving_meters` and each vehicle's `driving_meters`, and `vehicle_metrics` no longer echoes
  `return_to_depot`. In the compiled layer `Vehicle` takes `start_location_index`,
  `end_location_index` (-1 for an open route) and `profile_index`, the plans take
  `durations=` / `distances=` (lists of matrices, one per profile; None for the straight-line
  fallback), and `driving_time` / the new `driving_distance` take an optional `profile`. With one
  profile the solvers search exactly as before (seeded, step-limited solves of both use cases,
  open and closed routes, both scoring paths, return the same routes and scores as before). The
  public CP-SAT library the pickup-delivery benchmark pins (external-solver v0.3.0) is frozen and
  reads the 0.5 input, so that benchmark's CP-SAT lane is marked as an expected failure. The two
  routing notebooks ask for `optimaru<0.6` until they are ported to the new input.
- **`solve_request` wrappers: the package is no longer written out.** The decorator behind the
  `solve_request` of the request use cases refused a function that was not under a package
  spelled `optimaru`. It now reads the package from its own module. Nothing changes for an
  installed optimaru; a copy of the package under another import name no longer fails when
  one of those use cases is imported.
- **Source layout: one C++ tree per use case.** `optimaru/<use case>/cpp/include/<ns>/` and
  `cpp/src/` are merged into `optimaru/<use case>/cpp/<ns>/`, where a header sits next to its
  source, filed by role under the engine's folder names: `solver` and `constraints.hpp` at the
  top, `model/` (`domain.hpp`, demo data, travel times), `score/` (the monolithic calculators),
  `constraints/`, and `moves/`, `construct/`, `accept/` where a use case has its own. The demo is
  `cpp/main.cpp`. Nothing changes in the Python package or in what the solvers do; C++ that
  includes a use case's headers follows the new paths (`"vrp/domain.hpp"` is now
  `"vrp/model/domain.hpp"`, `"vrp/score_calculator.hpp"` is `"vrp/score/score_calculator.hpp"`),
  with `optimaru/<use case>/cpp` as the include directory.
- **Benchmarks: vehicle routing with time windows.** `benchmarks/vehicle-routing` runs two new
  series, `--series solomon` (Solomon's 56 instances of 100 customers) and `--series homberger`
  (Gehring & Homberger's 300, 200 to 1000 customers), against the OR-Tools Routing solver with a
  time dimension. They are scored by the DIMACS convention under which CVRPLIB lists its
  best-known solutions: distance alone, every distance truncated to one decimal (the harness
  works in tenths). The files and best-known solutions are read at a pinned commit of the
  PyVRP/Instances repository, and the rescoring replays each route's schedule, so a missed
  window is reported as infeasible. `--jobs N` runs N single-threaded runs side by side.
  `scripts/publish_benchmarks.py` reads `vrptw-solomon.json` and `vrptw-homberger.json` into a
  results block of their own and two homepage data sets, and every homepage data set now names
  the machine it was measured on (`--machine`, so one publish run takes one machine's results). A
  run that is both incomplete and over capacity now prints `n unassigned` rather than `infeasible`,
  as the publisher already did. The publisher refuses a sampled run (`--limit-per-bucket`) of
  Set X or Gehring & Homberger, whose tables would read as the whole series.

## 0.5.2

**From 0.5.1.** Two additions: `solve` and `solve_request` can run on the optimaru API with an API
key, and project job scheduling gets a move that rebuilds the schedule from its order (on by
default, so its results differ from 0.5.1). The rest is benchmarks, CI, tests and notebooks.

- **Solving on the optimaru API with one setting.** The optimaru API is the Enterprise
  edition: this engine run as a hosted service, whose solve request is the Python call. With
  an API key, in the environment (`OPTIMARU_API_KEY`) or in code
  (`optimaru.use_api("om_live_...")`), `solve(model, ...)` and `solve_request(request, ...)`
  send the problem there, wait for the solve job and return what they return on this
  machine: a new solved model, or the response model. `OPTIMARU_API_URL` or
  `use_api(key, url=...)` names another API than `https://app.optimaru.com`, and
  `optimaru.use_local()` solves here again. `config` travels as the `SolverConfig` fields
  that differ from the defaults and `constraints` as the picks in their order, so the same
  seed and step limit give the same result there as here on the same engine version. What
  cannot be sent is refused, not solved here without notice: a problem built from the
  compiled classes (pass its model), the `solve(problem)` of vehicle routing, pickup and
  delivery, order picking and employee scheduling (call `solve_request`), a callback
  (`on_new_best`, `select`), a non-finite number and a setting the engine refuses. School
  timetabling keeps solving here, with a `RuntimeWarning` once (the API takes it in a request
  of its own); the compiled `Solver` class used directly is the engine itself and always
  runs here. What the API refuses or fails at raises `optimaru.ApiError` (`status`, `code`,
  `detail`, `retry_after`). A solve is a job the call waits for, for at most twice its time
  limit (times its parallel starts, for a request) and ten minutes more: a look at it that
  fails for a reason that passes (the network, a 5xx, a 408, a 429) is tried again for a
  tenth of that wait and at least a minute, as is the read of its result,
  and interrupting a solve once its job exists cancels it. The key goes to that API only
  (https, or http to localhost without a proxy; no redirect followed), and the first solve
  sent there is logged at INFO on the `optimaru` logger. No new dependency: the standard
  library and pydantic. Without a key nothing changes and nothing is sent. Every use case's
  `solve`, and the `solve_request` of the four request use cases and of school timetabling,
  are wrapped for this (`__wrapped__` is the function that solves here); their signatures
  are unchanged.

- **CI: benchmarks run when a pull request touches them.** A CP-SAT comparison job (and the
  vehicle routing benchmark job) runs on a pull request that changes its benchmark project or
  its use case, all of them when the shared runner (`benchmarks/cpsat-common/`), `ci.yml` or
  the Python and build files every benchmark installs (`optimaru/*.py`, `setup.py`,
  `pyproject.toml`, `CMakeLists.txt`) change, and all on a manual run of CI and on a weekly
  one (Sunday 18:00 UTC). A change to the C++ engine alone runs the three jobs whose C++
  bench checks scores against Python (conference and meeting scheduling, school timetabling)
  and no other. A push to `main` runs the CP-SAT jobs only up to their install, which keeps the
  build caches warm for pull requests. A smoke run takes one instance per scale
  (`--one-per-scale` skips the seeds `seeded()` repeats a scale on), and the school
  timetabling job also runs track 1's cross-check gate. `school-timetabling-bench.yml`
  and `vrp-public-bench.yml` are run by hand only. A CI run took 7 to 9 minutes on every pull
  request, most of it in the smoke runs; one that changes no benchmark now waits only for the
  build and test jobs (the longest about 2.5 minutes).

- **Project job scheduling: a move that rebuilds the schedule from its order.**
  `SerialScheduleMove` (`SolverConfig.serial_schedule_moves`, on by default; drawn on at most
  a fifth of the steps, `custom_move_probability = 0.2`) reads the start dates of the working
  schedule, changes the order they give (one allocation's place, a few neighbours, a
  precedence chain or a project, an execution mode, or the order of the schedule pushed to
  the right) and places every allocation again as early as its predecessors and the
  renewable resources allow, late projects first. Single changes of a delay stalled some
  percent above what the order allows. After 30 s on one thread the RG30 makespans are 63 /
  75 / 55 / 73 / 72 (66 / 82 / 59 / 76 / 75 before; OR-Tools CP-SAT on 8 workers 62 / 74 /
  56 / 73 / 71), the 20 generated instances of that shape end shorter on all 20 (21% in
  sum), and the comparison ladder is better on 9 instances and the same on 11. A seed's
  result differs from 0.5.1; `serial_schedule_moves = False` gives the earlier search.

- **Benchmarks: every table has 20 instances or more.** The 17 generated comparisons run
  ladders of 20 instances: a few sizes with several seeds of the generator each, the first
  instance of a size keeping its name and the others numbered from 2 (`medium-2`, ...;
  `cpsat_plugins.benchmark.seeded`), and food packaging 20 plants of different sizes. The
  RCPSP runner generates instances in the shape of RG30 (`--synthetic N`,
  `--synthetic-seeds`), published as a second table beside Pat1-Pat5 (20 instances of 30 to
  120 activities); the synthetic pickup-delivery table has one row per size and instance
  seed (21 rows, 10 to 400 requests; `--synthetic-seeds`); school timetabling's track 2 runs
  20 schools of 3 to 60 classes (`--sizes ladder`, or any class count that is a multiple of
  3) and writes its results as JSON (`--out`), which `scripts/publish_benchmarks.py` reads as
  `timetabling.json` in place of numbers copied by hand (an `extra.json` is refused). Track 2's
  CP-SAT time (`wall`) now includes building the model, so it is not comparable with older
  `RESULTS_track2.md` files. The Li & Lim head-to-head table adds
  the first 15 requests of each instance.
- **Benchmarks: every instance is generated in Python.** The C++ quality benches read
  instance files and generate nothing; no solver, constraint or published comparison table
  changes.
  - School timetabling, track 1: `school_timetabling_cpsat/gen_quickstart.py` generates the
    S/M/L schools and the fixed cross-check instance, and writes each as JSON (CP-SAT, the
    evaluator) and as a token file (`.sttxt`, the C++ bench). `st_quality_bench` is now
    `st_quality_bench <instance.sttxt> <seed> <seconds> [parallel_solver_count]` and
    `st_quality_bench crosscheck <crosscheck.sttxt>`; `school-timetabling-compare` writes the
    instances itself, as before from `--seed`. The bench used to build them with
    `std::shuffle`, which gives another school per standard library; the Python generator
    draws from `random.Random(seed)` alone. The presets are the same, the schools are new
    ones: `RESULTS.md` has a track-1 table on them (the engine's S 175 / M 350 / L 666 soft
    at 30 s) and says which instances each older table is of. Track 2 and track 3 already
    generated in Python and are unchanged, as is the homepage's table (track 2).
  - Conference scheduling and meeting scheduling: `cs_quality_bench` and `ms_quality_bench`
    take a dumped instance of the CP-SAT comparison (`<instance.cstxt|.mstxt> <seed>
    <seconds> [knobs]`) in the place of `demo` and `scaled:N`, whose generators are gone
    (0.5.1 is the last release with them; they are also in the `v0.5.0` tag). `benchmarks/<slug>/dump_instances.py` writes the
    instances, as bed allocation's does, so a tuning run and the comparison solve the same
    problems. `<ns>_quality_bench crosscheck <file>` scores a fixed assignment, and the dump
    script prints the use case's own score of it: `--check <bench>` compares the two, and
    every constraint's raw cost, on every instance, and CI's `benchmark-cpsat` job runs it.
  - The three readers refuse an index outside its table, and a seed or a budget that is not
    a whole number.
  - The guides keep the tuning history measured on `scaled:N` and say where those instances
    came from. Each has a new table of the as-move default against `asMove=0` on the
    comparison's instances: it wins on the smaller ones and not on the largest two of either
    use case (meeting scheduling's `xlarge`: a mean objective 17.5% worse over 12 seeds).
    No default changes with this.
  - `tests/test_layout.py` holds a C++ bench to reading a file that a Python writer names.
- **Tests and docs pick the defaults by name, not by position, in every use case.** Lists
  such as `[*get_constraints()[:-1], WorkloadImbalanceCost(weight=1)]` or `[:3]`, `[:9]`,
  `[1:]` meant "every default, with this one replaced"; a constraint added to the catalog,
  as the extending guides teach, would have been silently dropped or would have displaced
  another pick (#117 fixed maintenance scheduling). The tests of 16 use cases, the snippets
  in the READMEs and `python.md` of seven, the docstrings of five packages and a CP-SAT
  parity test now select by name in catalog order: the docs with the plain comprehension
  (`[X(...) if spec.name == "x_cost" else spec for spec in get_constraints()]`), the tests
  with `tests/_picks.py` (`replace_default`, `without`, `only`), which fails on a name that
  matches no pick or several. Meeting scheduling's and tournament scheduling's raw-cost
  metadata tests took their unit constraints as the first five or two of
  `list_constraints()`; they now name them (`UNIT_CONSTRAINTS`), and their guides say to
  add a new unit constraint's name there instead of editing a slice. The five
  extending guides that explained a slice (and employee scheduling's, which named one in a
  test) no longer do. No expected score changed: the picks are the same lists.
  `tests/test_layout.py` fails on an index or slice of `get_constraints()`, `constraint_info()` or
  `list_constraints()` in the tracked tests, docs, package sources, benchmarks, notebooks
  and the root README.

- **Notebooks on 0.5.1.** Every notebook in `examples/` is saved with outputs from optimaru
  0.5.1 and asks for it; `examples/README.md` names that version. Facility location's next
  steps name `swap_facility_moves`, and bin packing's description of its search names the
  trade move. Twelve of the twenty-two print and draw exactly what they did on 0.5.0. Bin
  packing and facility location print new numbers from their new moves: bin packing's rush
  drums are now repaired by the search, as its text now says. With warm starts fixed (#110)
  the restart experiments moved for 0.5.0 were run again. Food packaging's rounds go back to
  50,000 steps, where they show their point and print what they printed on 0.4.3; sports
  league scheduling's new-seed restarts climb again, and its text no longer says that a
  restart stalls at once; it says what a climbing new-seed line means. The others keep the
  step budgets that make their cells repeat (knapsack's rounds and move sets, food
  packaging's rush-order replan, maintenance scheduling's runs, rounds and urgent-job
  replan); bed allocation's new admissions keep seed 3, since seed 7 returns one plan at
  every budget, and drop the 3,000,000-step restart, which returned the 100,000-step plan;
  its text now says a long restart can drift as far from the old plan as a solve from
  scratch.

## 0.5.1

**From 0.5.0.** One fix first: in the seven use cases that search in stages, a solve that
starts from a given solution (`with_initial_solution`, a request's `initial_solution`)
searches as in 0.4.3 again; 0.5.0 could return the given solution unchanged (#110). What
else changes a result: bin packing and facility location have new moves, so a seed's
result there differs from 0.5.0; tournament scheduling searches a solve with
`constraints=` as it searches the default one, so a seed's result with `constraints=`
differs; and in employee scheduling the default solve no longer judges a pinned shift on
the four per-shift constraints, as the docs and the solve with `constraints=` already had
it, so a schedule whose pinned shift breaks one of them scores 0 there where it scored
`-1hard`. What changes without changing a result: a solve with constraints is faster where
some of them are at weight 0, with the same scores for a seed and a step limit; school
timetabling solves with a new soft constraint that has no weight field, where it raised;
and every demo instance is `generate_demo_data()`, with the five earlier names kept as
aliases. The entries on notebooks, benchmarks, tests and guides are about the repository,
not the wheel.

- **Benchmarks: external-solver `v0.3.0`.** The benchmark projects pin the external-solver
  release that follows optimaru 0.5, the links into its sources point at that tag, and their
  lock files record the version of this checkout (0.5.1 with this release). In `v0.3.0` the
  worker count of a CP-SAT `solve` is `parallel_solver_count`, the name of the engine's
  keyword (`num_workers` is still read), and its employee scheduling plugins say constraint
  where they said rule (`SchedulePlugin` was `RulePlugin`); the runners and the READMEs here
  use the new names. No table changes: the CP-SAT models are unchanged since `v0.2.3`.
- **Notebooks on 0.5.0.** Every notebook in `examples/` is saved with outputs from optimaru
  0.5.0 and asks for it; `examples/README.md` names that version. The four that build a request
  use the names of 0.5: `time_limit_seconds`, and in employee scheduling
  `default_constraints()`, `model_input.constraints` and `constraint_totals`. Twelve of the
  twenty-two print and draw exactly what they did on 0.4.3, and four move within the noise of
  solves that stop on the clock. The other six are of use cases whose search changed, and some
  of their experiments no longer showed their point; those now run on a step budget or another
  seed: knapsack's comparison of move sets (20,000 steps each, `core_repack_moves` off beside
  the other moves) and its restart rounds, bed allocation's new admissions, food packaging's
  rounds and rush-order replan, maintenance scheduling's short runs, restart rounds and
  urgent-job replan. Maintenance scheduling's comparison of ruin and recreate on and off is
  gone: over 8 and 12 seeds it makes no clear difference there on 0.5.0.
- **Fixed: a solve from a given solution in the seven use cases with stages (#110).** In
  0.5.0 bed allocation, food packaging, knapsack, maintenance scheduling, max-cut, quadratic
  assignment and sports league scheduling ran late acceptance in stages on every solve, also
  one that starts from a solution the caller gave (`with_initial_solution`, a request's
  `initial_solution`). A stage starts over from the start's score, which on such a solve is
  where the search already stands: it loosened nothing and was taken at each stall in the
  place of the ruin-and-recreate kick. A solve whose improvements come from the kicks then
  returned its start once the budget had room for stages.
  - Now only a solve that the construction starts has stages (`optimaru::nothing_placed`, or
    the use case's own seed flag). A solution that places only a part counts as given.
  - The engine also ends the stages by itself when a search stalls before it has found
    anything better than its start, whatever started it: a construction that no move improves
    has none either, which matters to a caller who sets `AcceptanceSettings::history_growth`
    directly.
  - Measured, a food packaging week with one new job, four seeds: improved on 4 of 4 at every
    step limit in 0.4.3 and again now, on 0 of 4 from 200,000 steps up in 0.5.0.
  - Measured, a bed allocation plan with five new stays, 12 seeds: a mean medium score of
    -10.33 after 10 million steps in 0.4.3 and now (the same table, seed by seed), -10.58 in
    0.5.0, where 2 of the 12 seeds ended worse under a larger step limit than under a smaller
    one.
  - On 36 instances of the seven benchmark ladders a solve from a given plan finds exactly
    what a build without stages finds, new best by new best. The 46 instances solved from
    the construction end on the same score as in 0.5.0 at 300,000 and at 3 million steps, so
    the benchmark tables stand.
  - The notebooks' restart experiments were moved to step budgets for 0.5.0 (the entry
    above) and have not been run again on this.
- **Bin packing: `TradeMove` and a fill tie-break.** `used_bins_cost` counts bins, so every
  packing with the same number of bins has the same score, and the search wandered from one
  to the next: on Falkenauer's triplets it ended one bin above the best known count. Two
  additions, both on by default. `TradeMove` (`bp/moves.hpp`, `SolverConfig.trade_moves`)
  trades up to two items of one bin for up to two of another so that the fuller of the two
  bins gets fuller, or, when no trade does that, so that both keep their loads with other
  items. And late acceptance takes a step that keeps the score when it does not lower the sum
  of the squared bin loads, and otherwise one time in eight (`bp/fill_late_acceptance.hpp`,
  `SolverConfig.fill_tie_break`). That sum is not part of the score: the score, the limits
  and `on_new_best` are as they were. On the 24 sampled Falkenauer instances (two seeds,
  10 s) no run ends above the capacity bound (39 of the 48 did before). The bound is the
  best known count the OR-Library file states for 23 of them, and one below it for
  `u120_19`. A seed's result in bin packing differs from 0.5.0.
- **Benchmarks: the bin packing table measured again.** With the two additions above the
  engine uses the best known number of bins the OR-Library file states on 23 of the 24
  Falkenauer instances of the table (on 6 before) and one bin fewer on `u120_19`, and CP-SAT
  is ahead on none (on the six triplet instances of 60 and 120 items before). The table of
  generated instances in `benchmarks/bin-packing` is measured again as well, with each part
  of the search switched off in turn.
- **Facility location: `SwapFacilityMove`, and a solve from scratch in stages.** The search
  could close a facility (`CloseFacilityMove`) but not put another in its place, so it kept
  the facilities it first settled on: on the 200-consumer comparison instance it ended with
  11 of CP-SAT's 12 facilities, 1.4% behind. `SwapFacilityMove`
  (`SolverConfig.swap_facility_moves`, on by default) opens a closed facility and closes the
  one that serves its surroundings in one move; the closed one's consumers go to their
  nearest facility with room, and each facility with room takes the consumers nearer to it.
  A solve that starts from nothing now also restarts late acceptance with a doubled history
  when it stalls (`late_acceptance_size` is the first stage's length), and from the first
  restart on it draws the macro moves on a tenth of the steps `custom_move_probability`
  allows. A solve from a given assignment has no stages and keeps the full gate.
  - Measured on the six instances of `benchmarks/facility-location` (30 s, three seeds): the
    mean cost above CP-SAT's is 0.07%, from 1.91%.
  - A short solve: after 50,000 steps the mean cost of a 200-consumer instance over 8 seeds
    is 3.10 million, against 3.22 million; it is lower at every step limit from 20,000 to 2
    million, also with 30 and with 1,200 consumers.
  - From a given assignment (36 seeds, 300,000 steps): 0.15% to 0.80% above CP-SAT's cost on
    the 60- and the 200-consumer instance, against 2.40% to 3.00%. A plan that needs one more
    facility for its new consumers keeps its facilities, as before: no move opens a facility
    without closing another.
  - A seed's result in facility location differs from 0.5.0.
- **Engine: `AcceptanceSettings::later_stage_custom_move_share`.** With `history_growth`,
  the gate on a use case's own move operators (`custom_move_probability`) is multiplied by
  this once late acceptance has started over for the first time. A later stage takes worse
  solutions for a long while, the adaptive selector counts outcomes and not what a move
  costs, and macro moves that each make a pass over the solution then take the steps of the
  moves that polish; the first stage, the descent from the start, keeps the gate as set. 1
  by default (no change); facility location sets 0.1.
- **Benchmarks: the facility location table measured again.** The engine has CP-SAT's score
  on the four instances up to 200 consumers (on two before) and is 0.02% and 0.29% behind on
  the two larger ones (1.4% to 3.3% behind on four before).
- **Python: every demo instance is `generate_demo_data()`.** The function that returns a use
  case's demo instance had five names; six use cases already called it `generate_demo_data`,
  five did not: `order_picking.build_demo_data`, `meeting_scheduling.demo_data` (the package,
  `models` and `_core`), `tournament_scheduling.models.demo_data`,
  `conference_scheduling.demo_conference` and `sports_league_scheduling.demo_schedule`. They are
  `generate_demo_data` now, with the same arguments and the same instance. The five old names
  remain as plain aliases of it in the modules that had them, without a warning, and are no
  longer in `__all__`. `tests/test_layout.py` checks from the source that a demo function has
  no other name.
- **Tests: maintenance scheduling picks the defaults by name, not by position.**
  `test_offset_zero_reproduces_the_plain_scores` took `get_constraints()[:5]` as "the four
  date constraints and `crew_conflict_cost`", so a constraint added to the catalog would
  have silently replaced one of them. It now takes every default with the tag conflicts
  squared and states offset 0 on each, so a new constraint is covered without a change; the
  snippet in `python.md` and the step in `extending.md` that warned about the slice follow.
- **Tests: the pickup-delivery and order-picking plugin tests compare a solve with an
  independent recompute.** Check (f) of `pdp_plugin_test` and `op_plugin_test` compared the
  solution's score with `ScoreCalculator::score()` of the same solution, but that call
  stores its result in the solution first, so both sides were one number. The check now keeps
  the score the plugin solve reported and compares it with the monolithic recompute; with
  the travel or walking weight doubled in the assembly it fails, as it passed before.
- **Employee scheduling: the default solve no longer judges a pinned shift on the per-shift
  constraints.** `es.solve(schedule)` and `es.calculate_score()` counted a pinned shift in
  `required_skill_cost`, `employee_unavailability_cost`, `undesired_day_cost` and
  `desired_day_cost`, while the components behind `constraints=` and `solve_request`, the
  constraint descriptions and `python.md` treated it as settled history that is not judged
  again. So the same schedule scored differently on the two paths: a pinned shift on a skill
  its employee lacks scored `-1hard` on the default solve and 0 with `constraints=`. The
  default solve now skips it too, so that schedule scores 0 on both, and a pinned shift on an
  unavailable, undesired or desired day no longer costs or earns its minutes there. The
  constraints between shifts (`shift_overlap_cost`, `max_one_shift_per_day_cost`,
  `min_rest_cost`) and `shift_count_imbalance_cost` count a pinned shift on both paths, as
  before. A schedule without pinned shifts scores as before; no benchmark instance pins a
  shift. `es_plugin_test` now pins shifts in its parity check and solves with pinned
  violations under `ScoreChecks::Full` on both paths.
- **Benchmarks: every public-instance runner has one form.** Pickup & delivery and
  project-job scheduling ran theirs as a command of the comparison package, while bin
  packing, quadratic assignment and assembly-line balancing kept a loose `bench/` package
  beside the project, run as `uv run --project cpsat python -m bench.run_bench`. Those three
  now follow the first two: `<use case>_cpsat/public_benchmark.py` (helpers in
  `public_benchmark_data.py`) with the command `<slug>-public-bench`, run with `uv run` from
  `benchmarks/<slug>/cpsat`; `bench/RESULTS.md` is `cpsat/PUBLIC_BENCHMARKS.md`, downloads
  are cached in the package's ignored `.cache/`, and bin packing's search-quality check is
  `bin-packing-quality-bench` (`bin_packing_cpsat/quality_bench.py`). Flags, output and
  `--json` are unchanged; the tests are `cpsat/tests/test_public_benchmark.py` and need no
  network. `tests/test_layout.py` checks that no `benchmarks/<slug>/bench/` package is left
  and that every `public_benchmark.py` has its `<slug>-public-bench` entry. A checkout that
  ran the old runners keeps its downloads in `benchmarks/<slug>/bench/.cache/`: still
  ignored, no longer read, so delete that `bench/` directory or move the archives to
  `cpsat/<use case>_cpsat/.cache/`.
- **Benchmarks: school timetabling's comparison is a package with a command.** Its
  three-track harness was a separate script project (`benchmarks/school-timetabling`,
  `st-bench`, not installed) whose four scripts imported each other as top-level modules and
  put the CP-SAT model and the engine on `sys.path` by hand, run as `uv run run_bench.py`.
  It is now the package `school_timetabling_cpsat` in the `benchmarks/school-timetabling/cpsat`
  project, next to the CP-SAT model `teacher_scheduling`, as every other use case has it:
  `run_bench.py` is `benchmark.py`, run as `uv run school-timetabling-compare` (`--track2`,
  `--track3`), and `evaluate`, `cpsat_quickstart` and `gen_canonical` run as
  `uv run python -m school_timetabling_cpsat.<module>`. The `st-bench` project and its lock
  are gone, one `uv sync` there builds the engine extension too, and
  `school-timetabling-bench.yml` syncs and runs only that project. Flags, outputs and the
  generated instances are unchanged (the S, M and L schools are byte-identical); `out/` is
  now under `cpsat/` when run with the default `--out-dir`.
- **Tournament scheduling: `TeamCountMove` and the guided change values run with picked
  constraints too.** `ts.solve(schedule, constraints=[...])` searched without the macro move
  that empties or refills whole teams, because the move read the monolithic calculator's
  counters, so on the demo it stayed on the 7-team optimum (medium 1.19523) where the default
  solve reaches medium 0 (6 teams of 12 slots). The move now reads its counts through a small
  type: the calculator's on the default path, as before, and counts of its own on the
  assembly, recounted from the schedule each time the move is drawn; `value_recommender`
  counts the day's teams off the schedule there. `team_count_moves` and `value_recommender`
  now apply to both paths, and the same seed and step limit end on the same schedule on both.
  - Demo, 1 million seeded steps: with the default constraints picked, medium 0 (soft
    -1.54919), from medium 1.19523; with `team_count_moves` off, medium 1.19523 on both paths.
  - The default path is unchanged: the same final score and the same number of new bests
    from the same seed and steps (demo and the 800-slot `xlarge` instance), and 2.33 million
    steps per second on `xlarge` before and after (medians of three seeded runs at 4 million
    steps, interleaved).
  - The assembly pays for the move as the default path does: 1.20 million steps per second
    on `xlarge`, from 1.73, and a better end after 1 million seeded steps (soft -6.97615,
    from -9.31891, which the default path also reaches).
  - A seed's result with `constraints=` differs from 0.5.0.
- **School timetabling: a new soft constraint no longer needs a fast-path weight field to
  solve.** Python read every soft constraint's weight off `canon.ObjectiveWeights` by name,
  on both paths, so a soft component added to the catalog made every `st.solve()` raise
  `AttributeError` until it had a field there (C++ struct, binding, stub), which the guide
  made part of its first step. Now a solve with `constraints=` weighs it at the pick's
  weight, and the default path, whose monolithic calculators do not score it yet, reports it
  in `penalties` and weighs it at its component default in `objective_value`, as the field
  will; `weights=` and `models.ObjectiveWeightsModel` refuse any other value for it (after
  the usual checks: a bool, NaN or a negative weight raises as anywhere else). A constraint
  with a field is read as before, and a field the catalog does not know fails the import. The example of
  `docs/use-cases/school-timetabling/extending.md` adds the field in step 5, with the
  monolithic terms; its steps 2 to 5 were applied, built and tested again.
- **School timetabling docs: the speed of a solve with `constraints=` as measured.** The
  python guide said the assembly runs at 35–55% of the monolith's move throughput (track 2
  at 10 s), and a fixed-step run on 0.4.3 had shown about 25%. Seeded single-thread solves
  of the track-2 schools (S and M 2 million steps, L 4 million, seeds 1 to 3) give a median
  of 46% on S, 62% on M and 37% on L, and 25% to 71% for one seed: the rate of both paths
  moves with the search. The python guide, the extending guide's step 5 and the track-2
  notes in `benchmarks/school-timetabling/RESULTS.md` now say so.
- **Engine: a constraint at weight 0 costs a move nothing.** An opt-in constraint that is off
  (weight 0) adds an exact 0 to the score, but a solve with constraints still computed it: on
  an assignment-shaped use case every move called its `delta_cost()` or `cost()`, on a
  sequence-shaped one every applied list edit did (the previews already left it out), and a
  global was sent every change. So `get_constraints()`, which holds the opt-in constraints at
  their weight 0, ran slower than the same picks without them, and slower with every opt-in
  constraint added.
  - A unit constraint at weight 0 is now left out of every move: member changes, list edits,
    batch ends, previews and the trial snapshot. Only a reset costs it, and
    `constraint_costs()` costs it on the current solution when it reports, so its raw cost is
    still reported. A report right after a reset costs nothing extra, which is what `solve`
    and the Python `constraint_costs()` do; a C++ caller that reports between moves pays one
    `cost()` per unit for each such constraint, every time.
  - A global is still sent every change by default, because a global may serve more than its
    own cost (aggregates a move source or another component reads). One that only feeds its
    own `cost()` can declare `idle_at_weight_zero()` (`GlobalConstraint`, described in
    `docs/extending.md`): at weight 0 it is then sent no change and is reset before its raw
    cost is reported. Assembly-line balancing's `workload_imbalance_cost`
    and max-cut's `partition_imbalance_cost`, the two globals with a default weight of 0, do.
  - A member of a compiled delta group is still evaluated with its group at weight 0; only its
    fold is left out.
  - No score changes, bit for bit: the weighted constraints are visited in the order they
    always were. Checked on seeded, step-limited solves with `get_constraints()`, three seeds
    each (assembly-line balancing 1 million steps, max-cut 2 million, vehicle routing and
    pickup and delivery 300,000): the final score and the sequence of new bests are those of
    main before this change. A solve without `constraints=` does not go through this code.
  - Measured on the same solves, one thread, medians of six runs with before and after taken
    in turns: assembly-line balancing (100 tasks) from 1.78 to 4.51 million steps per second,
    pickup and delivery (100 requests, 10 vehicles) from 54 to 70 thousand, max-cut (400
    vertices) from 3.53 to 3.59 million. Vehicle routing (100 visits, 10 vehicles) stays where
    it was, 14 and 13 thousand, inside the spread of its runs (12 to 14).
  - The step-by-step guides said that a pick at weight 0 is still computed and measured what
    it cost; those passages and their figures are re-measured on this version.

## 0.5.0

**Upgrading from 0.4.** Two things can break a caller; the entries below have the details.
pydantic 2.11 or newer is required (was 2.5). And JSON written by the models uses the new
names only: `time_limit_seconds` and `parallel_solver_count` in a request (were `timelimit`
and `num_workers`), `constraints` and `constraint_totals` in employee scheduling (were
`rules` and `rule_totals`). The earlier names are still read, in JSON, as keywords and as
attributes, so what a caller sends keeps working, and employee scheduling's Python names
with "rule" in them (`default_rules()`, `Rule`, `RULE_MODELS` and the others) are the
constraint names under a second name. Seven use cases search differently, so a seed's
result there differs from 0.4.3: bed allocation, food packaging, knapsack, maintenance
scheduling, max-cut, quadratic assignment and sports league scheduling. So does a solve
with constraints in vehicle routing or pickup and delivery that asks for more than one
parallel start: it runs them now. The entries on notebooks, benchmarks and guides are
about the repository, not the wheel.

- **Vehicle routing and pickup and delivery: parallel starts on a solve with constraints.**
  `parallel_solver_count` (also a request's field; `num_workers` is its earlier name) had no effect when a plan was scored
  with constraint plugins: a list passed as `constraints`, a request with a vehicle limit, a
  pinned stop or a required vehicle, or a plan with groups. Those solves now run that many
  starts, start *i* on `random_seed + i` and on its own copy of the constraints, and return
  the best, as a solve on the core rules does. With one start nothing changes. On generated
  grouped plans four starts end 0.8% to 2.4% shorter than one in the same 4 s (vehicle
  routing, four classes) and 2.1% shorter (pickup and delivery), longer in none of the 25
  pairs. In C++,
  `Solver::solve(plan, makeCalculator)` takes a factory that builds one calculator per
  start; the overload that takes a calculator stays a single start. Vehicle routing's
  `solve_request` leaves visit groups to the engine, as pickup and delivery's does since
  0.4.3. Both solvers refuse a bad `SolverConfig` before the plan is touched: the check ran
  after the unassigned pool was cleared, and in pickup and delivery after the pair
  construction.
- **Notebooks.** Every notebook in `examples/` is saved with outputs from optimaru 0.4.3 and
  asks for it; `examples/README.md` names one version again. Nineteen of the twenty-two show
  what they showed before. Three move within the run-to-run noise of solves that stop on the
  clock, and no text quotes a number that moved: conference scheduling and meeting scheduling
  print slightly different scores, and order picking's chart of rounds takes another path
  through its middle rounds to the same printed end.
- **Benchmarks: the lock files record optimaru 0.4.3.** The benchmark projects install
  optimaru from this checkout, and their locks name its version: they still said 0.4.2 after
  the release, so the first `uv sync` rewrote them. Nothing else moves; the projects stay on
  external-solver `v0.2.3`, which needs no change for 0.4.3.
- **`solve` for a problem, `solve_request` for a pydantic request, in every use case.** The
  pydantic path had two shapes: four use cases took a request through `models.solve_request`,
  the others took their problem model through `solve`, and school timetabling took dicts.
  Every use case now has both entry points, and the package exports both
  (`optimaru.<use case>.solve_request` is `models.solve_request`).
  - *New:* a request model in the other 17 and in school timetabling: `models.<Name>Request`, the problem model as
    `model_input` with the settings of one solve, and `models.solve_request(request, *,
    constraints=None)`, which returns what `solve` returns for that model. School
    timetabling's `TimetableRequest` holds the problem as the new `TimetableProblemModel`
    with `mode`, `weights` and `initial_solution`, and `solve_request` returns the new
    `TimetableResultModel`; the package now imports its models with itself.
  - *Renamed:* the settings of a request have the names of `solve`'s keywords in every use
    case: `time_limit_seconds` (was `timelimit`), `random_seed`, `parallel_solver_count`
    (was `num_workers`), `stop_at_first_feasible`, and the new `full_assert`, beside
    `solver_parameters`. The shared base is `optimaru._models.SolveRequest`. `timelimit` and
    `num_workers` are still accepted as aliases, in JSON, as keywords and as attributes; a
    dump uses the new names. `model_copy(update=...)` reads the old names too, and refuses a name given with its old name.
  - *Employee scheduling:* `ScheduleRequest` has `random_seed` and `stop_at_first_feasible`
    at the top level like the others; `settings.random_seed` and
    `settings.stop_at_first_feasible` are the same fields under another name (a top-level
    value wins once it is given). Its `solve_request` takes `constraints=`, a list of specs
    that replaces `model_input.constraints` for the solve, and it reads `solver_parameters`
    and `full_assert` too.
- **pydantic 2.11 or newer.** The request models read their earlier field names through
  `validate_by_name` / `validate_by_alias`, which pydantic has from 2.11 (the floor was 2.5).
- **Constraints, not rules.** Employee scheduling called its constraints rules in its API and
  guides; every use case now says constraints. `SchedulingInput.rules` is
  `SchedulingInput.constraints`, `default_rules()` is `default_constraints()`, `Rule`,
  `RuleBase` and `RULE_MODELS` are `ConstraintModel`, `ConstraintModelBase` and
  `CONSTRAINT_MODELS`, `rule_model()` is `constraint_model()`, and `RuleTotal` /
  `ScheduleSolution.rule_totals` are `ConstraintTotal` / `constraint_totals`. The earlier
  names are kept as aliases: `rules` and `rule_totals` are read from JSON and as
  attributes (`rule_totals` read-only), and the old functions and classes are the new ones under a second name.
  *Breaking for JSON consumers:* a dump writes the new names only, so code that reads
  `rules` from a dumped input or `rule_totals` from a dumped solution must read
  `constraints` and `constraint_totals`. The same holds for `timelimit` and `num_workers`
  in a dumped request. The guides and docstrings of the other use cases say "core
  constraints", "coupling constraints" and so on where they said rules for constraints.
- **Late acceptance in stages of growing history.** A late acceptance history is a trade
  between converging fast and finding more, and the use cases set one short length (400 to
  3,200 steps), so a small instance converged within a fraction of a second and the kicks
  alone had the rest of the budget: quadratic assignment, which has no kicks, did nothing
  for the last 29.9 of 30 seconds on 14 facilities. The engine's new
  `AcceptanceSettings::history_growth` (C++; off by default) restarts late acceptance from
  the start's score with the history that many times longer once the search has converged
  and found no new best for half as long as the next stage would take, as long as that
  stage fits in the budget; the best solution is kept as always. It is on, at 2, in **food
  packaging, knapsack, max-cut, quadratic assignment and sports league scheduling**, where
  `late_acceptance_size` is now the first stage's length. Measured on every instance of
  their five benchmark ladders at 30 s over three seeds: 62 runs better, 33 equal, 1 worse
  (a knapsack by 1 in 17,470). In the published tables sports league scheduling has 7 to
  13% less travel, quadratic assignment ties CP-SAT up to 16 facilities (it was behind at
  14 and 16), and the mean gap to the best known values of the 28 QAPLIB instances with a
  reference goes from 2.22% to 0.22%, 18 of them at the best known value. Every other use
  case searches exactly as before. In the five, the ruin & recreate kicks fire differently
  from the first step on: stagnation counts from the last improving move, and a kick waits
  at least two histories. With a time limit, the stage a solve reaches depends on the
  clock; a solve whose step limit ends it before the clock matters repeats for a seed. A
  stage does not know the `unimproved_*` limits: one shorter than a stage ends the solve
  inside it, with the best solution so far. A history stops growing at 2^20 entries (16 MB
  per start).
- **Knapsack: `CoreRepackMove`.** Sorted by value per weight, what the greedy leaves to
  decide sits in a narrow band around the first item the capacity leaves out, and an
  improving exchange there is two items for one or larger, which no flip or swap reaches:
  the 500 to 5,000 item instances of the benchmark stayed 1 to 3 below their optimum. The
  new move (`ks/moves.hpp`, `SolverConfig.core_repack_moves`, on by default) takes a window
  of that order around the break item, frees the capacity its selected items hold and
  fills it with the most valuable subset of the window, a small 0/1 knapsack solved exactly
  by dynamic programming over the weight; the acceptor judges the trade. It looks at the
  capacity only (the score judges resources, groups and dependencies), declines when its
  table would pass a million cells, and is drawn on at most one step in a thousand. All
  seven benchmark instances now end on CP-SAT's value, the four large ones within 0.01 s.
  Parallel starts run the solver's own search (a registered move does not reach the
  engine's multi-start threads).
- **Late acceptance in stages: bed allocation and maintenance scheduling too.** Measured
  on their eleven benchmark instances at 30 s over three seeds. Maintenance scheduling: 13
  of 15 runs better, the mean soft score 24%, 27%, 3.4%, 3.8% and 0.1% better from the
  smallest instance up (the two worse runs: 28 jobs on seed 1, the published one, and 48
  jobs by 2 in 259). Bed allocation: 2.8%, 1.7% and 3.7% better up to 183 stays, the
  20-stay instance on CP-SAT's value on every seed, and within 0.3% either way on the three
  larger instances, where few stages fit. Facility location was measured too and stays as
  it was: its 60-consumer instance got worse on all three seeds.
- **Stages: a restart no longer delays the next one.** The patience before a kick or a
  stage is read from the average gap between new bests, and the gap from the last best of
  one stage to the first of the next spans the whole restart, so after a stage that found
  something the search waited about twice that stage's length before it moved on. That gap
  is now left out of the average. Measured on the six ladders with stages and kicks or
  restarts to gain from, at 30 s over three seeds: sports league scheduling 2.0% less
  travel on average (11 runs better, 4 worse), max-cut 5 better and none worse, bed
  allocation and food packaging level (+0.4%, +0.1%), maintenance scheduling level (6
  better, 5 worse), quadratic assignment the same on every run. The stages are their own
  engine header now, `accept/history_stages.hpp` (`optimaru::HistoryStages`), with unit
  tests of the lengths, the cap and when a stage is due.
- **Benchmarks: the seven tables with stages and QAPLIB measured on this build**
  (2026-11-12). Of their 46 instances the engine has the best score on 45 (18 of them ties)
  and CP-SAT on one: the 14-job maintenance schedule, -3145 against -3133. In 0.4.3,
  before the entries above, CP-SAT had the better score on 14 of the 43 instances those
  tables had.
  QAPLIB: mean gap 0.26% (2.22% before), 17 of 28 at the best known value.
- **Benchmarks: three more rungs, five tables and QAPLIB measured again.** `random25`
  (quadratic assignment), `g1600` (max-cut) and `teams12` (sports league scheduling) join
  their comparison ladders.
- **Docs: adding a constraint, step by step, in every use case.** Each use case has
  `docs/use-cases/<slug>/extending.md` ("Adding a constraint" under its name on the docs
  site). It takes one new constraint through that use case's own files in six steps: change
  a constraint that exists from Python, write a new one as a component, check it, make it
  cheaper per move, put it on the default fast path, measure. Every snippet comes from a patch
  that was compiled and tested, and every figure was measured, on 0.4.3, on the use case's
  demo or a generated instance; each guide says how its two scoring paths differ (which
  constraints the default path scores, what a step is, whether a pick at weight 0 is still
  computed, when `on_reset()` runs) instead of repeating one text. The "Adding a hard or soft
  cost" list in each use case's README is now a pointer to that guide, and
  `docs/extending.md` stays the reference for the contracts. `tests/test_layout.py` requires
  the guide for every use case and holds it to the code: the number of constraints its first
  paragraph states, and every test and C++ test target it names.

## 0.4.3

- **Vehicle routing: visit groups with a partial order.** Visits that share a `group`
  (`VisitModel.group`, a name; `Visit.group_index` on a plan) are one job: they ride one
  vehicle together, or all stay unassigned. `after` (`Visit.after_visit_indices`) lists the
  visits of the same group served before a visit, a partial order on the group; an order
  with a cycle or one that leaves the group is refused. Two new hard constraints at weight
  1000 score it: `visit_group_cost` (the grouped visits not where most of their group is,
  the same counting as pickup-delivery's `request_group_cost`, now the engine's
  `optimaru::GroupPlacement`) and `visit_order_cost` (per vehicle, the pairs served the
  wrong way round). Both answer the move previews. Groups are placed whole before the
  engine's construction, and the use case's first domain move, `groupRuinRecreate`, carries
  a group between vehicles as one unit (`SolverConfig.group_ruin_recreate`,
  `group_ruin_max_visits`); it is registered only for a plan with groups, so a plan without
  them is solved exactly as before. Every entry point scores a grouped input on the
  constraint assembly (`solve_request`, `vrp.solve(plan)`, `Solver.solve(plan)`), on a
  single start, and `calculate_score(plan)` reads a grouped plan the same way (C++:
  `vrp::calculateScore`). Engine-only: the CP-SAT reference reads neither field.
  `list_constraints()` and `constraint_info()` have two more rows.
- **Every acceptance rule has its parameters.** Vehicle routing, quadratic assignment and
  semiconductor scheduling let `SolverConfig.acceptor_type` name seven rules, but each bound the
  parameters of only some of them, so `GREAT_DELUGE` kept its water level at the start's score,
  `STEP_COUNTING_HILL_CLIMBING` ran at a fixed size, and in vehicle routing
  `SIMULATED_ANNEALING` started at temperature 0, which is hill climbing. The three now share
  one set of attributes with the same defaults: `entity_tabu_size` (7),
  `simulated_annealing_starting_temperature` ((0, 0) = automatic) and
  `simulated_annealing_temperature_fraction` (0.01), `great_deluge_water_level_step` ((0, 0)),
  `step_counting_hill_climbing_size` (400), `record_to_record_start_gap` (0.02) and
  `record_to_record_end_gap` (0.0), each checked when it is set. Only one default search
  changes: simulated annealing in vehicle routing, which now starts at 1% of the start's soft
  level (the driving time; the medium level of unassigned visits does not count). In C++ the
  fields are the new `optimaru::AcceptanceConfig` base (`optimaru/solver_config.hpp`), the
  automatic temperature is the engine's (`AcceptanceSettings::start_temperature_fraction`), and
  `optimaru::python::bind_acceptor_type()` binds the enum.
- **Pickup and delivery joins the shared pieces.** Its `SolverConfig` has the acceptance
  attributes above (it had `acceptor_type` and the two record-to-record gaps), so simulated
  annealing no longer starts at temperature 0 there either: it starts at 1% of the start's
  driving time. In C++ its `Score` is the engine's `HardMediumSoftScore`, and its bindings use
  `bind_score()`, `bind_constraints()` and `bind_acceptor_type()`. Its two record-to-record
  gaps are now checked when set (finite and >= 0, a `ValueError` otherwise); nothing else
  changes in Python.
- **Pickup and delivery: a grouped plan is scored the same by every entry point.** The C++
  `Solver::solve(plan)`, and with it Python's `Solver(config).solve(plan)`, scored a plan with
  request groups on the seven core rules, which leave `request_group_cost` out, so a split
  group came back as feasible; only `pdp.solve(plan)` and `solve_request` switched to the
  default constraints. The engine now switches itself (`PdpRoutePlan::hasRequestGroups()`),
  on a single start, and `calculate_score(plan)` (C++: `pdp::calculateScore`) reads a grouped
  plan the same way instead of overwriting its score with the core rules'. As in vehicle
  routing, a request alone in its group changes nothing: such a plan stays on the core rules,
  where 0.4.2 switched for any `group`. With `pair_construction_heuristic` off, a grouped plan
  now starts as any other does there: the engine's construction places every stop, where
  `pdp.solve(plan)` used to leave the caller's unassigned pool for the search to route.
  `request_group_cost` answers the move previews since it counts with
  `optimaru::GroupPlacement`, and answers them piecewise for a plan without groups; the
  default set still applies every move, because its three request-coupling constraints do
  not preview.
- **Pickup and delivery notebook re-run on 0.4.2.** `examples/pickup-delivery.ipynb` is saved
  with outputs from optimaru 0.4.2: the same problem now ends at 5.2 hours of driving, where
  0.4.1 ended at 5.4. Its rounds of more search are 10,000 steps each (were 0.3 seconds),
  because 0.4.2 settles within one 0.3-second round and both lines of the chart stayed flat.
- **Benchmarks: the projects pin external-solver `v0.2.3`.** That release lists the engine's
  new `request_group_cost` among the pickup-delivery constraints the CP-SAT model has no
  plugin for (selecting it there is an unknown-constraint error, as with
  `required_vehicle_cost`); its models are those of `v0.2.2`, so no published result moves.
  The benchmark projects' lock files record optimaru 0.4.2. Six of the projects (conference
  scheduling, food packaging, meeting scheduling, order picking, sports league scheduling,
  task assigning) had no `[build-system]` table, so uv did not install them and the commands
  their READMEs give (`uv run <slug>-compare`, `uv run pytest -q`) did not run; they have
  the table the other fifteen have now, and declare pytest in a `dev` dependency group, so
  a plain `uv sync` installs it. `tests/test_layout.py` holds every benchmark project to a
  `[build-system]` table and to one external-solver tag, and the links into external-solver
  to that tag.
- **Layout and names: one form for what every use case has.** No behavior changes.
  - The C++ quality benches left the package tree: `optimaru/<use case>/cpp/bench/` is now
    `benchmarks/<slug>/cpp/<ns>_quality_bench.cpp` (bed allocation, conference scheduling,
    meeting scheduling, school timetabling; conference scheduling's file was
    `quality_bench.cpp`), next to the comparison it belongs to, as the C++ tests are under
    `tests/<use case>/cpp/`. The bench targets and their binaries' paths under `build/` are
    the same.
    A use case's `cpp/` holds only `CMakeLists.txt`, `bindings.cpp`, `include/` and `src/`.
  - School timetabling's C++ tests carry the use case's prefix like every other target:
    `st_canonical_test`, `st_canonical_plugin_test` (were `canonical_test`,
    `canonical_plugin_test`; files, targets and ctest names).
  - Semiconductor scheduling's tests use the names the other use cases' tests use:
    `fixtures/web_demo.json` (was `data/web-demo.json`) and `cpp/fab_fixtures.hpp` (was
    `fab_test_support.hpp`).
  - Three benchmark projects are named after their use case like the other seventeen
    that run an external-solver model:
    `flight_crew_scheduling_cpsat`, `project_job_scheduling_cpsat` and
    `sports_league_scheduling_cpsat` (were `flight_crew_cpsat`, `project_job_cpsat`,
    `sports_league_cpsat`), with the commands `flight-crew-scheduling-compare`,
    `project-job-scheduling-compare`, `project-job-scheduling-public-bench` and
    `sports-league-scheduling-compare`. `scripts/publish_benchmarks.py` no longer keeps a
    table of exceptions for them.
  - Every benchmark project declares pytest in the `dev` dependency group. Ten declared it
    as an extra and school timetabling's CP-SAT project in a group named `test`, so a plain
    `uv sync` there installed no pytest and `uv run pytest -q` could not start. The READMEs
    and CI now say `uv sync` without `--all-groups --all-extras` / `--extra dev`.
  - Guide titles: the use case's name in sentence case, without "(C++ / Python)"; every
    `python.md` is `# optimaru.<use case> (Python)`; six `cpsat/README.md` titles follow the
    other nine (`<Use case> CP-SAT`).
  - `tests/test_layout.py` holds the `cpp/` contents and the `dev` group.

## 0.4.2

- **Pickup and delivery: request groups.** Requests that share a `group`
  (`DeliveryModel.group`, a name; `Delivery.group_index` on a plan) are one job: they ride
  one vehicle together, or all stay unassigned. Their stops stay ordinary stops, visited in
  any order between other requests' stops. The new constraint `request_group_cost` (hard,
  weight 1000, flippable) counts the grouped requests that are not where most of their
  group is. Construction and the request moves place a group as one unit, each request at
  its cheapest slot pair once the earlier ones are in, and leave all of it unassigned when
  no single vehicle has room; the pair move, the pair exchange and the pair ruin stay
  inside a group. A `required_vehicle` on one request, a pinned stop or a request already
  on an initial route binds the whole group to that vehicle, and two requests of a group
  bound to different vehicles (by a required vehicle or a pinned stop) are refused.
  `solve_request` scores groups whenever a request names one, and so does `pdp.solve(plan)`
  for a plan with a `group_index` set (both then score the whole default set). Engine-only:
  the CP-SAT reference does not read `group`. `list_constraints()` and `constraint_info()`
  have one more row, before `unassigned_requests_cost`. A plan without groups is solved
  exactly as before.
- **Engine: `MemberChangeGlobalConstraint`.** A global constraint that keeps its aggregates
  from joins and leaves alone derives from `optimaru::MemberChangeGlobalConstraint<Solution>`
  (`optimaru/score/decomposed_objective.hpp`) and writes `on_member_changed()` only; ten use
  cases declared that base themselves. The comment that opens each use case's
  `constraints/common.hpp` now holds what is particular to the use case and points to the
  engine header and `docs/extending.md` for the rest. No score changes.
- **Bindings: the part every use case repeated is two engine helpers.**
  `optimaru::python::bind_constraints()` binds `constraint_costs()`, `list_constraints()` and
  `constraint_info()` off a default assembly, and `bind_score()`
  (`optimaru/python/score_binding.hpp`) binds the `Score` class of the engine's two score
  types. The Python functions, their arguments and their results are the same; the
  docstrings of `_core.constraint_costs` and `_core.list_constraints` are now the same text
  in every use case.
- **Engine: the three-level score is one type.** `optimaru::HardMediumSoftScore`
  (`optimaru/score/hard_medium_soft_score.hpp`) replaces the identical `Score` structs that
  bed allocation, food packaging, project job scheduling and vehicle routing each declared,
  with `to_engine_score()`, `to_engine_score_limit()` and `from_engine_score()` for the fold
  into the engine's two levels. Each use case's `Score`, `toEngineScore()` and
  `fromEngineScore()` keep their names and results. `kNoLevelFloor` moves to
  `optimaru/score/levels.hpp`. Nothing changes in Python.
- **Pickup and delivery: the search works in whole requests.** Three new move operators take
  a pickup and its dropoff out of a route together and put them back together, at the
  cheapest feasible slot pair, so the acceptor is offered plans with every request whole
  instead of split ones to reject. `requestRuinRecreate` takes 1 to
  `request_ruin_max_requests` requests out (random, related, the costliest, one route's, or
  adjacent stretches of nearby routes) and reinserts them in random order or by regret, with
  blinking; requests waiting unassigned join the reinsertion. `bundleRelocate` moves up to
  `bundle_max_requests` requests whose pickups follow each other on a route to one other
  route, and `bundleExchange` swaps two such bundles. A slot pair is checked in O(1) from a
  per-route timeline (departures, latest feasible arrivals, loads), against the capacity,
  the time windows and the vehicle limits that are set (`max_end_time`,
  `max_route_duration`, `max_travel_time`, `max_stops`, pinned stops, a required vehicle).
  Construction uses the same scan, so the first plan keeps those vehicle limits too (it
  checked capacity and time windows only). `SolverConfig` gains `request_ruin_recreate`,
  `request_ruin_max_requests` (20), `bundle_moves` and `bundle_max_requests` (3); the two
  switches are on by default, so a seeded solve no longer walks the path it did, and the
  two counts refuse a value below 1. `pdp_demo`'s control flag is `--stop-moves-only` now
  (it was `--no-pair-moves`) and turns every request-level operator off. Both results
  blocks of `benchmarks/pickup-delivery` are measured again (30 s, seed 0). On the 56 Li &
  Lim instances the engine's mean distance goes from 7.5% above the best known to 0.8%
  below it (the harness minimizes distance only, so a plan with more vehicles can be
  shorter than the best known), the worst instance from +22.0% to +2.4%, the instances
  more than 1% above from 43 to 2, and the vehicles used from 485 to 409 (best known:
  402). The generated instances of 25 to 400 requests come out 2% to 10% shorter.
- **Engine (C++): features no use case used are removed.** Gone from the engine headers: the
  chain solution shape (`Shape::Chain`, `ChainObjective`, the chain overload of
  `Solver::solve()`, the `chain::` link helpers), `WeightedObjective`, `explain_score()`,
  `rescore()` and `ScoreBreakdown`, background solves (`solve_in_background()`,
  `BackgroundSolve`) and derived state (`DerivedState`, `Solver::add_derived_state()`, the
  fourth argument of `Editor`). None of the 22 use cases used any of them, so the Python
  package does not change, and a seeded, step-limited solve gives the same result as before.
  What a C++ caller uses instead: `DecomposedObjective::constraint_totals()` for the score
  per constraint, and `Solver::solve()` on a thread of its own, stopped with
  `request_stop()`, for a solve in the background.
- **School timetabling benchmark: the CP-SAT package keeps only what the benchmark runs.**
  `benchmarks/school-timetabling/cpsat` still carried parts of the application it came from
  that no benchmark and no test of the model used: a workbook importer, timetable and
  school-system exports, a timetable inspection report, a sample workbook, and settings read
  from environment variables. They are removed (about 2,250 lines) with the two dependencies
  only they needed (`openpyxl`, `pydantic-settings`). The model, its constraints and the three
  benchmark tracks are unchanged.
- **More instances in every engine-vs-CP-SAT comparison.** Each of the 17
  comparisons on generated or demo instances now runs a ladder of five to
  seven instances of growing size, 99 in all (was 38), and every results
  block is measured again. The smallest rungs are ones both solvers finish;
  on the largest the exact model often returns nothing within the budget,
  and the tables say so. `benchmarks/README.md` now states how a CP-SAT run
  is timed: the 60 s stop past the budget, and the level-by-level solve of
  the models whose score does not fit one 64-bit objective.
  - Conference scheduling, maintenance scheduling, meeting scheduling, sports
    league scheduling and task assigning had only their demo data. Their
    `benchmark.py` has a seeded generator in the shape of that data, and the
    demo instance stays as one rung. Food packaging runs its demo generator at
    six sizes.
  - The benchmark projects pin external-solver `v0.2.2` (was `v0.1.0`; the
    models are the same). Its level-by-level solve used to end without a
    solution when the first level found none in its share of the budget (10 s
    of 30 s with three levels); the first level now keeps the time that is
    left. Two rungs whose whole result was that early end, the 4-line plant of
    food packaging and the 240-task instance of task assigning, are back in
    their ladders, and the five comparisons that use the level-by-level solve
    (conference scheduling, food packaging, meeting scheduling, task assigning,
    tournament scheduling) were measured on that release.
  - The comparison runner takes `--solver engine` or `--solver cp-sat`, so the
    single-threaded engine runs and the CP-SAT runs can be measured side by
    side. The publisher joins the two files (`compare/<slug>.engine.json`,
    `compare/<slug>.cp-sat.json`) after checking that they belong together,
    and refuses a comparison that lacks a run of either solver. Every result
    records its seed and workers.
  - `pickup-delivery-public-bench` and `project-job-public-bench` take `--out
    FILE` and rewrite it after every instance, so an interrupted sweep keeps
    what it measured.
  - The publisher refuses a routing file that was run on chosen instances
    (`--only`) or whose two series used different seeds, and publishes a
    pickup-delivery file of one backend with the other as not run.
  - The SALBP details workbook must name its columns: a missing header is an
    error, no longer a fallback to fixed columns.
- **A parallel start that reaches the target stops the others.** With
  `parallel_solver_count` above 1 and a target (`stop_at_first_feasible`, `best_score_limit`),
  each start used to stop on its own, so `solve()` returned only when the slowest start had
  reached the target or run out the time limit. Now the first start to reach it ends the run:
  the others stop at their next step and hand over their best so far, and the best of all
  starts is returned. That solution can score lower on the levels below the target than
  the best of all starts run to the end did, which is what the earlier return costs. Which
  start gets there first depends on the threads, so in that combination the same seed can
  give a different solution from run to run; without a target, or with one start, a seeded
  solve is as reproducible as before. C++: the same holds for
  `Solver::solve_multistart()` and `optimaru::solve_parallel_starts()`.
- **Benchmarks on whole public data sets.** The public-instance harnesses now run
  whole sets or stated samples instead of a few instances, and every results
  block is measured again on 0.4.1: CVRPLIB Set X (all 100) and Augerat's Set A
  (all 27), the Li & Lim PDPTW set (all 56, beside the best-known solutions),
  RG30 Pat1–Pat5, Falkenauer bin packing (three per class), QAPLIB (the 33
  instances with 30 to 50 facilities) and SALBP-1 (five per data set).
  `scripts/publish_benchmarks.py` writes those tables and one homepage entry per
  data set. What changed in the harnesses:
  - *Vehicle routing.* Set X does not fix the fleet, and the best-known solutions
    of 22 of its instances use more routes than the `-kN` of their name, which the
    harness used as the fleet. Every backend now gets a fleet that cannot bind on
    Set X (30% above the capacity lower bound, plus three); Set A keeps `-kN`.
    `--series a` runs Set A and `--only NAME` picks instances of a series.
  - *Pickup and delivery.* One Li & Lim unit is ten seconds instead of one, so
    travel is rounded to a tenth of a unit and a request of the `lr` and `lrc`
    classes can no longer be left out for free (their 10-unit service time was
    under a whole service minute). `--instance`, `--requests` and `--synthetic`
    repeat, `--all` runs the archive (whole instances unless `--requests` is
    given), `--json` prints the results with each run's outcome, and the engine
    runs single-threaded whatever `--workers` says, as the READMEs stated.
  - *Project scheduling.* The RG30 archive is checked by the SHA-256 of its five
    instance files: the archive itself is rebuilt upstream, and the pinned archive
    checksum no longer matched. `--all`, a repeatable `--instance` and `--json`
    are new, and the engine runs single-threaded there too.
  - *Quadratic assignment.* `--all` stopped at `kra30a`: the harness re-scores
    each QAPLIB reference permutation and read every solution file as the
    facility of each location, while four files list the location of each
    facility. Both readings are tried. `kra32`'s file states 88900 while its
    permutation scores 88700, which is recorded as an erratum; any other
    mismatch still stops the run.
  - *Bin packing.* `--sample-per-class N` picks N evenly spread instances of each
    Falkenauer class.
  - *Assembly line balancing.* The best-known values of the medium (n=50) data
    sets were read from the wrong columns of their details workbook, which has
    one more column; the columns are now found by their headers.
- **Meeting scheduling: `parallel_solver_count` runs that many starts.** It was ignored: the
  solver set the engine's start count and then called the engine's single-start entry point,
  so `solve(..., parallel_solver_count=4)` searched once, on one thread. It now runs the
  engine's multi-start, as the other use cases do: start *i* searches with `random_seed + i`
  and the best score wins. A solve with one start, and one with `constraints=...` (always
  single-start), returns what it returned before.
- **C++: every `Solver::Config` field is snake_case, and the common ones come from a shared
  base (breaking for C++ callers).** A `Config` mixed `time_limit` and `seed` with
  `parallelSolverCount`, `ruinRecreateMaxRuinCount` and `nearbyProbability`; every camelCase
  field is now snake_case (`parallel_solver_count`, `ruin_recreate_max_ruin_count`,
  `nearby_probability`, ...). The fields each of the 22 use cases declared for itself (the
  limits, the seed, the parallel starts, the score checks, `on_new_best`, and the ruin &
  recreate knobs) are declared once, in `optimaru::SolverConfigBase<Score>` and
  `optimaru::RuinRecreateConfig` of the new `optimaru/solver_config.hpp`, which also holds
  what every solver did with them: `check_config()`, `settings_from()` and
  `solve_parallel_starts()`. A use case's `Config` derives from the bases and declares only
  its own knobs. Python is not affected: every `SolverConfig` keeps its attributes and their
  defaults, and a seeded solve walks the same path.
- **Maintenance scheduling: `SolverConfig` gains `ruin_recreate_as_move_weight` and
  `ruin_recreate_as_move_max_ruin`.** The C++ solver already had the two knobs
  (destroy-and-repair as an ordinary move judged by the acceptor; 0, the default, turns it
  off), but Python could not set them.
- **Semiconductor scheduling: a wrong problem type is a `TypeError`.** `solve()`,
  `calculate_score()`, `constraint_costs()` and `constraint_items()` raised `AttributeError`
  for a value that was neither a `SemiconductorSchedule` nor a
  `models.SemiconductorScheduleModel`; they now say which two types they take, as the other
  use cases do.
- **Flight crew scheduling ignores `FCS_*` environment variables.** Three overrides a
  tuning session left in the solver (`FCS_DESCENT_WEIGHT`, `FCS_ASMOVE_WEIGHT`,
  `FCS_ASMOVE_MAXRUIN`) are gone.
- **Engine (C++): unused settings removed.** `AcceptanceSettings::rrt_steps`,
  `rrt_exponential` and `rrt_compare_to_best` were set by nothing; record-to-record travel
  keeps the schedule it always ran, linear against the best score. `Solver::clear_stop()`
  is gone too: a stopped solver stays stopped.
- **Notebooks.** The notebooks in `examples/` are saved with outputs from optimaru 0.4.1 again.
  The conference-scheduling notebook read a `hard` key that `constraint_costs()` no longer
  returns and did not run; a few sentences that named a result the outputs no longer show are
  reworded, and the food-packaging rounds use 50,000 steps.
- **Importing a use case imports its models.** In 15 use cases `import optimaru.<use case>`
  left `optimaru.<use case>.models`, and with it pydantic, for the first call that needed a
  model. They now import it with the package, as `assembly_line_balancing`, `bin_packing`,
  `knapsack`, `max_cut`, `pickup_delivery` and `quadratic_assignment` already did (school
  timetabling, whose `solve()` takes dicts, still does not). pydantic is a dependency of
  `optimaru`, so nothing new has to be installed; the first import of one of the 15 takes
  about 35 ms longer (`vehicle_routing` 15 ms to 48 ms, `employee_scheduling` 25 ms to
  72 ms, measured with `python -X importtime` on one machine), which is the time the first
  model call used to take. On the package,
  `with_initial_solution` (and `vehicle_routing.solve_request`) is now the `models` function
  itself, with its docstring and annotations, instead of a wrapper around it.
- **A star import of five modules binds their own names only.** `models` in `knapsack`,
  `max_cut`, `quadratic_assignment` and `semiconductor_scheduling`, and
  `employee_scheduling.helpers`, had no `__all__`, so `from ... import *` also bound the names
  they import (pydantic's `BaseModel` and `Field`, for example). They now list their own
  classes and functions, as the other modules do. Every `__all__` in the package is sorted.

## 0.4.1

- **One `solve()` for every use case (breaking for seven).**
  `optimaru.<use case>.solve(problem, ...)` now exists in all 22, takes the same
  keywords (`time_limit_seconds`, `random_seed`, `parallel_solver_count`,
  `stop_at_first_feasible`, `full_assert`, `on_new_best`, `config`,
  `constraints`) and returns the solved problem, with the score on it.
  - *Breaking:* in `assembly_line_balancing`, `bin_packing`,
    `facility_location`, `knapsack`, `max_cut`, `quadratic_assignment` and
    `semiconductor_scheduling`, `solve()` returned the `Score`. It now returns
    the problem it was given: write `uc.solve(problem).score` for a compiled
    problem, or read `score_hard` / `score_soft` from the solved pydantic
    model.
  - *Breaking:* given a pydantic model, `solve()` in
    `assembly_line_balancing`, `knapsack`, `max_cut`, `quadratic_assignment`
    and `semiconductor_scheduling` wrote the result into that model. It now
    returns a new solved model and leaves the one passed in as it was, as the
    other use cases do: write `model = uc.solve(model)`. Code that keeps
    reading the model it passed in does not fail, it reads the unsolved
    values. (`calculate_score(model)` still fills in the score fields of the
    model it is given.)
  - *New:* `solve()` in `bin_packing`, `conference_scheduling`,
    `facility_location`, `food_packaging`, `maintenance_scheduling` and
    `sports_league_scheduling` also takes the use case's pydantic problem
    model and returns a solved model, as the others do. (Employee scheduling,
    order picking, pickup & delivery and vehicle routing keep
    `models.solve_request` for their request models.)
  - *New:* `solve()` in `employee_scheduling`, `pickup_delivery` and
    `vehicle_routing`; the `full_assert` keyword in the 15 use cases whose
    `solve()` lacked it; `SolverConfig.full_assert` in those three and
    `SolverConfig.parallel_solver_count` in `employee_scheduling`.
  - *Stricter:* `SolverConfig` in `pickup_delivery` and `vehicle_routing`
    rejects `parallel_solver_count <= 0` and `late_acceptance_size < 0`, and in
    those two and `order_picking` a `ruin_recreate_rewards` list that does not
    hold exactly 4 values, with the `ValueError` the other use cases raise.
- **Engine: repeated instances in `ConstraintAssembly`.** A by-name edit or
  lookup (`weight()`, `level()`, `hard()`, `soft()`, `exponent()`, `offset()`,
  `clip()`, `find()`, `drop()`, and `add()`'s replacement) of a name the
  assembly holds several times now throws `std::invalid_argument`. It used to
  touch the first instance only, so `weight("x", 0)` after `add_instance()`
  left the second instance in the score. New overloads take the instance,
  counted from 0: `weight(name, instance, w)` and the same for the other
  setters, `find(name, instance)` and `drop(name, instance)`.
  `instance_count(name)` says how many there are and `drop_all(name)` removes
  them all. `find(name)` throws for such a name as well, where it used to
  return the first instance; `contains(name)` never throws. A name held once
  behaves as before, and so does the Python API,
  which never edits a repeated name.
- **Engine: repeated picks share the raw cost.** The second and later picks
  of a constraint used to run its cost and delta code once more each. They
  now join as repeats (`ConstraintAssembly::add_repeats()`, which the Python
  bindings use), and `DecomposedObjective` asks one instance of a unit
  constraint per unit and shapes the answer for each pick. Scores do not
  change. A vehicle-routing solve with `TravelTimeCost()` and
  `TravelTimeCost(exponent=2)` took about a quarter more steps per second, and
  one with a third pick at `exponent=3` about half more (400 visits). Picks
  are still computed separately when the engine handles them differently (one with a negative
  threshold next to one without), for constraints with domain parameters
  (employee scheduling), for the members of a compiled delta group, and for
  global constraints. `add_instances()` keeps independent instances.
- **Docs: the cost of a negative threshold.** The guides now say that a
  negative `offset` with `clip=True` (a fixed charge per non-zero unit) is
  recomputed for every unit a move changes, which about halves the steps per
  second of a vehicle-routing solve.
- **Docs and messages.** The guides, docstrings and comments describe each use
  case in its own terms and no longer compare it with the examples it was
  derived from. Two `optimaru.project_job_scheduling` error messages changed
  wording with them (a non-renewable global resource, a standard job with no
  execution mode). No behaviour changes.
- **Repository layout.** The source tree now has the shape of the package it
  builds. `optimaru/` is the one Python package. The engine headers moved from
  `include/optimaru/` to `optimaru/cpp/optimaru/` (the include path stays
  `#include "optimaru/..."`), and each use case moved from
  `use-cases/<slug>/{cpp,python}` into its subpackage `optimaru/<use case>/`,
  with its C++ in `optimaru/<use case>/cpp/`. Tests moved to `tests/` (engine,
  shared constraint base, one directory per use case), and the guides to
  `docs/`. The standalone per-use-case packages (`vrp_routing`,
  `st_timetabling`, ...) and their 22 copies of the constraint-spec base are
  gone: everything imports `optimaru.<use case>`. `setup.py` finds the use cases
  and their sources itself. The installed package and its
  API do not change.
- **License.** A new `THIRD-PARTY-LICENSES` file ships in the wheels and the
  sdist. It carries the notices and license texts of the C++ runtime libraries
  that the wheel repair tools bundle into the musllinux wheels (libstdc++ and
  libgcc, GPL-3.0-or-later with the GCC Runtime Library Exception) and the
  Windows wheels (the Microsoft Visual C++ runtime). The 0.4.0 wheels bundle the
  same libraries without it.
- **Builds.** One `uv sync` at the root builds every extension in place, and
  one CMake project (`cmake -B build`) builds the engine and every use case's
  C++ tests. `OPTIMARU_USE_CASES` narrows either build to some use cases.
- **Docs.** `docs/extending.md` is a step-by-step guide to adding a move or a
  cost, and a documentation site (MkDocs, with an API reference generated from
  the sources) is built from `docs/` and published on GitHub Pages. The engine
  layout in the README lists every directory. `CONTRIBUTING.md` and a section
  near the top of the README give the short version of adding a constraint or
  a move and link to the guide.
- **Bindings.** The part of `SolverConfig` that every use case shares (the
  limits, the seed, `parallel_solver_count`, `late_acceptance_size`,
  `full_assert`, `ruin_recreate_rewards`) is bound by one helper,
  `optimaru::python::bind_solver_config`, instead of 22 copies. Names, defaults
  and error messages are unchanged.
- **Engine internals.** The step loop (`search/local_search.hpp`) and the
  decomposed objective (`score/decomposed_objective.hpp`) are shorter: the
  move mix, the kick's polish loop and the adaptive selectors share one
  sampling and scoring path, the score levels fold in one place, and the
  built-in per-constraint profiler (the undocumented `ES_PROFILE` environment
  variable) is gone; use a sampling profiler instead. A seeded, step-limited
  solve gives the same result as before. Two source-incompatible changes for
  C++ code that includes the engine headers: `ListMove::Kind` enumerators are
  PascalCase like every other engine enum (`Kind::Segment`, `Kind::TailSwap`,
  ...), and `GreedyRepair::candidate_count` is replaced by
  `ruin_candidate_count`.
- **Initial solutions.** `with_initial_solution` in
  `optimaru.flight_crew_scheduling` and `optimaru.project_job_scheduling`
  raises `ValueError` for a problem that repeats an id, like the other use
  cases.

## 0.4.0

First release.

- **Python package.** `pip install optimaru` installs one package with every
  use case as a subpackage (`optimaru.vehicle_routing`,
  `optimaru.school_timetabling`, ...), as prebuilt wheels for Linux, macOS and
  Windows on Python 3.11 and later. No C++ toolchain is needed.
- **Engine.** A header-only C++17 metaheuristic engine under
  `include/optimaru/`, with no dependencies and no domain code:
  - three solution shapes (assignment, sequence and chain) and derived state
    kept up to date around every write;
  - incremental scoring with `Score` (int64 hard, double soft), written as an
    `Objective` or summed from named components (`WeightedObjective`,
    `DecomposedObjective`);
  - construction heuristics (first fit, first fit decreasing, cheapest
    insertion), acceptors (hill climbing, late acceptance, entity tabu,
    simulated annealing, great deluge, step counting hill climbing,
    record-to-record travel) and assignment and sequence moves mixed by weight;
  - nearby selection and adaptive ruin and recreate (random, related, worst,
    SISR and route ruin with regret-k recreate);
  - stop conditions on wall time, stall time, steps, stall steps and a target
    score; multi-start solves and background solves (`solve_in_background()`)
    that report status, stop on request and rethrow a failure from `wait()`;
  - score explanation (`explain_score()`, `rescore()`) and a full-check mode
    (`ScoreChecks::Full`) that compares every incremental score with a full
    recompute.
- **22 use cases**, each a C++ domain with a pybind11 Python package, tests and
  a README: assembly-line balancing, bed allocation, bin packing, conference
  scheduling, employee scheduling, facility location, flight crew scheduling,
  food packaging, knapsack, maintenance scheduling, max-cut, meeting
  scheduling, order picking, pickup and delivery, project-job scheduling,
  quadratic assignment, school timetabling, semiconductor scheduling, sports
  league scheduling, task assigning, tournament scheduling and vehicle routing.
  Each package builds and tests on its own from `use-cases/<slug>/python`.
- **Constraint contract**, the same in every use case:
  - every constraint is one named component (`<Subject>Cost`, Python name
    `<subject>_cost`) whose raw cost is 0 when nothing is violated;
  - `constraint_info()` lists the constraints with their default weight and
    level; `constraint_costs()` returns the raw per-unit costs of a solution,
    and the `constraints.score()` helper re-prices them under any selection
    without solving again;
  - each pick takes five knobs: `weight`, `level` (`"hard"`, `"medium"` where
    the use case has a medium level, or `"soft"`), `exponent`, and `offset` /
    `clip`, which shift the shaping per unit as a threshold
    (`max(0, x - offset) ** exponent`) or as the literal
    `(x - offset) ** exponent`;
  - a constraint may be picked several times, each instance with its own knobs
    and parameters; the instances add up;
  - guards keep scores meaningful: rewards never go hard, the literal offset
    formula and raw costs that can be negative stay off the levels that count
    toward the hard score, structural constraints keep their level, and the
    hard total saturates instead of wrapping.
- **Examples.** One Jupyter notebook per use case in `examples/`, with
  visualizations.
- **Benchmarks.** Every use case but vehicle routing is compared with OR-Tools
  CP-SAT on the same instances and rescored by the use case's own evaluator;
  vehicle routing is compared with the OR-Tools Routing solver on CVRPLIB Set X.
  The CP-SAT models come from the separate
  [external-solver](https://github.com/optimaru/external-solver) repository,
  except school timetabling's, which stays in `benchmarks/`. Pickup and
  delivery, project-job scheduling, bin packing, quadratic assignment,
  assembly-line balancing and vehicle routing also run on public instance sets
  (Li & Lim, RG30, Falkenauer, QAPLIB, SALBP, Augerat), downloaded on demand as
  SHA-256 pinned files.
- **License.** Apache License 2.0. NOTICE states that the engine is a modified
  derivative of Timefold Solver (itself derived from OptaPlanner and OptaPy),
  lists the use cases and benchmark harnesses derived from Timefold
  Quickstarts, and includes pybind11's BSD-3-Clause license, which the
  compiled extensions embed.
