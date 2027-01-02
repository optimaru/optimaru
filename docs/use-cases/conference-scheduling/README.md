# Conference scheduling

Give every talk of a conference a timeslot and a room, so that speakers and rooms are free, related talks do not clash, and tags and preferences are respected.

Derived from the Timefold Quickstarts `conference-scheduling` example (Apache-2.0; see the repository [NOTICE](../../../NOTICE)), with modifications.

## Usage

```python
from optimaru import conference_scheduling as cs

schedule = cs.generate_demo_data()
cs.solve(schedule, time_limit_seconds=5.0, random_seed=42)   # solves in place
print(schedule.score)
```

The keywords of `solve` and what it returns are the same in every use case: [One way to solve](../../solving.md). [python.md](python.md) has the rest of the Python API.

## Model

The solver decides one number per talk, `slot_room`: its timeslot and its room together.

`slot_room = (position in timeslots) x (number of rooms) + (position in rooms)`, or -1 for a talk that is not placed.

| Field | Meaning |
|---|---|
| `talk_types` | the names of the talk types; `talk_type` is a position in it |
| timeslot `start_minute`, `end_minute` | minutes from one origin for the whole conference; a new day starts at every multiple of 1440 |
| timeslot and room `talk_types` | the types allowed there. A room with an empty list allows none |
| room `capacity` (0) | seats; only compared between rooms |
| room and speaker `unavailable_timeslots` | positions in `timeslots` |
| talk `speakers`, `prerequisite_talks` | positions in `speakers`, in `talks` |
| talk `theme_track_tags`, `sector_tags`, `content_tags`, `audience_types`, `audience_level` (0), `language` ("en") | what makes two talks related, or different |
| talk `mutually_exclusive_talks_tags` | talks that share one may not overlap |
| talk `favorite_count` (0) | how popular the talk is |
| talk `crowd_control_risk` (0) | above 0 = draws a crowd |
| talk and speaker `required_`, `preferred_`, `prohibited_`, `undesired_` + `timeslot_tags` or `room_tags` | tags compared with the `tags` of the timeslot or the room |
| talk `pinned` (false) | the talk keeps its `slot_room`; it must have one |
| `minimum_consecutive_talks_pause_in_minutes` (30) | the break a speaker needs between two talks |

- An unplaced talk costs nothing in the score.
- Every timeslot, room and speaker needs its own `id` and every talk its own `code`. A repeated one raises `ValueError`.
- Positions out of range raise `ValueError` for a talk's type, speakers and `slot_room`. In `unavailable_timeslots`, `prerequisite_talks` and the `talk_types` lists they are skipped without a message.

## Constraints

Each default constraint keeps one total for the whole schedule, in minutes.

| Constraint (Python name) | C++ component | Default level | Default weight | Raw cost (one global total; 0 = no violation; a reward is <= 0) |
|---|---|---|---|---|
| `talk_type_incompatibility_cost` | `TalkTypeIncompatibilityCost` | hard | 100'000 | sum of max(duration, 1) minutes for each talk whose timeslot does not admit its talk type, and again when its room does not |
| `room_unavailability_cost` | `RoomUnavailabilityCost` | hard | 100'000 | sum of the timeslot's duration in minutes for each talk in a room that is unavailable then |
| `room_conflict_cost` | `RoomConflictCost` | hard | 1'000 | sum of overlapping minutes for each pair of talks in the same room |
| `speaker_unavailability_cost` | `SpeakerUnavailabilityCost` | hard | 100 | sum of the timeslot's duration for each unavailable speaker of each talk (speaker-minutes) |
| `speaker_conflict_cost` | `SpeakerConflictCost` | hard | 10 | sum of shared speakers x overlapping minutes for each pair of overlapping talks |
| `talk_prerequisite_talks_cost` | `TalkPrerequisiteTalksCost` | hard | 10 | sum of the combined duration of both talks for each prerequisite that ends after its dependent talk starts |
| `talk_mutually_exclusive_talks_tags_cost` | `TalkMutuallyExclusiveTalksTagsCost` | hard | 1 | sum of shared mutually-exclusive tags x overlapping minutes for each pair of overlapping talks |
| `consecutive_talks_pause_cost` | `ConsecutiveTalksPauseCost` | hard | 1 | sum of the combined duration of both talks for each pair sharing a speaker without the minimum pause between them |
| `crowd_control_risk_cost` | `CrowdControlRiskCost` | hard | 1 | sum of the timeslot's duration for each risky talk (crowd_control_risk > 0) in a timeslot holding three or more risky talks |
| `speaker_required_timeslot_tags_cost` | `SpeakerRequiredTimeslotTagsCost` | hard | 1 | sum of required tags the timeslot lacks x its duration, per speaker of each talk |
| `speaker_prohibited_timeslot_tags_cost` | `SpeakerProhibitedTimeslotTagsCost` | hard | 1 | sum of prohibited tags the timeslot carries x its duration, per speaker of each talk |
| `talk_required_timeslot_tags_cost` | `TalkRequiredTimeslotTagsCost` | hard | 1 | sum of required tags the timeslot lacks x its duration, per talk |
| `talk_prohibited_timeslot_tags_cost` | `TalkProhibitedTimeslotTagsCost` | hard | 1 | sum of prohibited tags the timeslot carries x its duration, per talk |
| `speaker_required_room_tags_cost` | `SpeakerRequiredRoomTagsCost` | hard | 1 | sum of required tags the room lacks x the timeslot's duration, per speaker of each talk |
| `speaker_prohibited_room_tags_cost` | `SpeakerProhibitedRoomTagsCost` | hard | 1 | sum of prohibited tags the room carries x the timeslot's duration, per speaker of each talk |
| `talk_required_room_tags_cost` | `TalkRequiredRoomTagsCost` | hard | 1 | sum of required tags the room lacks x the timeslot's duration, per talk |
| `talk_prohibited_room_tags_cost` | `TalkProhibitedRoomTagsCost` | hard | 1 | sum of prohibited tags the room carries x the timeslot's duration, per talk |
| `theme_track_conflict_cost` | `ThemeTrackConflictCost` | soft | 10 | sum of shared theme tracks x overlapping minutes for each pair of overlapping talks |
| `theme_track_room_change_cost` | `ThemeTrackRoomChangeCost` | soft | 10 | sum of shared theme tracks x the combined duration for each same-day pair of talks in different rooms |
| `sector_conflict_cost` | `SectorConflictCost` | soft | 10 | sum of shared sectors x overlapping minutes for each pair of overlapping talks |
| `audience_type_theme_track_conflict_cost` | `AudienceTypeThemeTrackConflictCost` | soft | 1 | sum of shared theme tracks x shared audience types x overlapping minutes for each pair of overlapping talks |
| `content_audience_level_flow_violation_cost` | `ContentAudienceLevelFlowViolationCost` | soft | 10 | sum of shared content tags x the combined duration for each pair where the lower-level talk ends after the higher-level talk starts |
| `content_conflict_cost` | `ContentConflictCost` | soft | 100 | sum of shared content tags x overlapping minutes for each pair of overlapping talks |
| `different_day_talks_cost` | `DifferentDayTalksCost` | soft | 10 | sum of (shared content tags + shared theme tracks) x the combined duration for each related pair on different days |
| `popular_talks_room_size_cost` | `PopularTalksRoomSizeCost` | soft | 10 | sum of the combined duration for each pair where the talk with fewer favorites has the larger room |
| `speaker_preferred_timeslot_tags_cost` | `SpeakerPreferredTimeslotTagsCost` | soft | 20 | sum of preferred tags the timeslot lacks x its duration, per speaker of each talk |
| `speaker_undesired_timeslot_tags_cost` | `SpeakerUndesiredTimeslotTagsCost` | soft | 20 | sum of undesired tags the timeslot carries x its duration, per speaker of each talk |
| `talk_preferred_timeslot_tags_cost` | `TalkPreferredTimeslotTagsCost` | soft | 20 | sum of preferred tags the timeslot lacks x its duration, per talk |
| `talk_undesired_timeslot_tags_cost` | `TalkUndesiredTimeslotTagsCost` | soft | 20 | sum of undesired tags the timeslot carries x its duration, per talk |
| `speaker_preferred_room_tags_cost` | `SpeakerPreferredRoomTagsCost` | soft | 20 | sum of preferred tags the room lacks x the timeslot's duration, per speaker of each talk |
| `speaker_undesired_room_tags_cost` | `SpeakerUndesiredRoomTagsCost` | soft | 20 | sum of undesired tags the room carries x the timeslot's duration, per speaker of each talk |
| `talk_preferred_room_tags_cost` | `TalkPreferredRoomTagsCost` | soft | 20 | sum of preferred tags the room lacks x the timeslot's duration, per talk |
| `talk_undesired_room_tags_cost` | `TalkUndesiredRoomTagsCost` | soft | 20 | sum of undesired tags the room carries x the timeslot's duration, per talk |
| `speaker_makespan_cost` | `SpeakerMakespanCost` | soft | 20 | sum of (last day - first day - 1) x 480 minutes for each speaker whose talks span more than two consecutive days |
| `audience_type_diversity_cost` | `AudienceTypeDiversityCost` | soft (reward) | 1 | sum of -(shared audience types x the timeslot's duration) for each pair of talks in the same timeslot |
| `audience_level_diversity_cost` | `AudienceLevelDiversityCost` | soft (reward) | 1 | sum of -(the timeslot's duration) for each pair of talks in the same timeslot with different audience levels |
| `language_diversity_cost` | `LanguageDiversityCost` | soft (reward) | 10 | sum of -(the timeslot's duration) for each pair of talks in the same timeslot with different languages |
| `disruption_cost` | `DisruptionCost` | soft | 1 (needs a reference plan; in no default set) | per (timeslot, room) value: talks the reference plan put there that are now in another timeslot or room, or unscheduled ([Replanning](../../solving.md#replanning-with-minimal-disruption)) |

- **Levels.** Each can be hard or soft (`level=`), except the `*_diversity_cost` rewards, which stay soft: `level="hard"` raises `ValueError`. There is no medium level.
- `audience_type_diversity_cost` rewards talks in one timeslot that **share** an audience type, despite its name.
- `disruption_cost` counts talks, not minutes: give it a weight in minutes.
- `talk_type_incompatibility_cost` is what keeps a talk in the timeslots and rooms that allow its type. If you leave it out, nothing does.

Weights, levels, `exponent`, `offset`, `clip` and picking a constraint twice work as in every use case: [Constraints: names and knobs](../../constraints.md). Here the default constraints have one total each, so the knobs shape that total.

```python
from optimaru.conference_scheduling.constraints import ContentConflictCost, get_constraints

cs.solve(schedule, constraints=[
    *get_constraints(),                                   # the defaults
    ContentConflictCost(weight=1, exponent=2, offset=60), # + (content-conflict minutes beyond 60)^2
])
```

## How it searches

- **Start**: talks are placed one by one, each in its best timeslot and room. The talks with the fewest allowed places go first.
- **Moves**: change the timeslot and room of one talk, swap those of two, ruin and recreate. The use case has no move of its own.

| Setting | Default | What it does |
|---|---|---|
| `acceptance.restart_segments` | 8 | splits the time limit into this many searches, each from the best of the one before. With a step limit or an `unimproved_*` limit there is one |
| `selection.compatible_value_probability` | 0.9 | how often a change draws only places that allow the talk's type |
| `selection.hot_talk_probability` | 0 (off) | how often the talk to move is one that breaks a hard rule |
| `strategies.ruin_recreate_weight` | -1 (automatic) | how often a small ruin and recreate is one of the moves; automatic is `0.2 / (timeslots x rooms)`, 0 is off |
| `acceptance.late_acceptance_size` | 0 (automatic) | 8 per talk, between 800 and 3200 |

## Starting from an existing solution

`with_initial_solution(problem, solution)` starts the search from a solved model or its JSON ([the shared contract](../../solving.md#starting-from-an-existing-solution)).

```python
from optimaru.conference_scheduling.models import ConferenceScheduleModel

problem = ConferenceScheduleModel.from_core(cs.generate_demo_data())
solved = ConferenceScheduleModel.from_core(schedule)            # `schedule` solved above
restart = cs.with_initial_solution(problem, solved).to_core()
cs.solve(restart, time_limit_seconds=5.0, random_seed=43)
print(restart.score)
```

- Talks are matched by `code`. Pinned talks keep the value they have on `problem`, whatever the solution says.
- `slot_room` holds positions. A solution that lists other timeslots or rooms, or the same ones in another order, raises `ValueError`.

`recommend_placements` and `explain_placements` say what another timeslot or room does to the score: [Recommend and explain placements](../../explaining.md).

## Extending

[Adding a constraint, step by step](extending.md) takes one new constraint through this use case's files. [Extending a use case](../../extending.md) has the contracts for moves, ruins and construction. The files are under `optimaru/conference_scheduling/cpp/cs/`:

| File | What it holds |
|---|---|
| `model/domain.hpp` | the problem and its `optimaru::SolutionTraits` (**assignment** shape: the value is `slot_room`) |
| `score/constraint/` | one component per constraint; `common.hpp` has the shared base |
| `constraints.hpp` | the default set, `defaultConstraints()`, made from the files of `score/constraint/` |
| `score/calculation/score_calculator.cpp` | the input checks, and the score of a finished schedule built from nothing |
| `score/calculation/tallies.cpp` | the raw totals of the default constraints, kept current for the talk that moves; the components read them |
| `move/custom/` | the place for a move of your own, one per file ([Adding a move](../../adding-a-move.md)). The build registers it and gives it a switch in `custom_moves` |
| `solver.cpp` | the engine setup; register a ruin of your own on the engine there. `construction.difficulty` sets the order of the start |

Build and test:

```sh
OPTIMARU_USE_CASES=conference_scheduling uv sync && uv run pytest -q tests/conference_scheduling
cmake -B build -DOPTIMARU_USE_CASES=conference_scheduling && cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/conference_scheduling/cs_demo 10      # solves the demo conference for 10 s
```

## Benchmark

[`benchmarks/conference-scheduling`](../../../benchmarks/conference-scheduling/README.md#results) compares this use case with OR-Tools CP-SAT on the same instances. In the latest run (2026-12-27, 30 s per solver, 20 instances) the engine was better on 19 and the demo was a tie. CP-SAT found no solution in time for the 13 instances with 70 talks or more.
