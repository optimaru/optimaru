# Constraints: names and knobs

A constraint measures one thing in a solution. Its **raw cost** is 0 when nothing is violated and positive otherwise. A **reward**, a quantity to maximize such as knapsack's `selected_value_cost`, has a raw cost of 0 or less.

You choose constraints with a list of picks. The list replaces the default set, so start from `get_constraints()` to keep it:

```python
picks = [VehicleCapacityCost(), TravelTimeCost(weight=10)]
```

Each pick has five knobs:

| Knob | Default | Meaning |
| --- | --- | --- |
| `weight` | None = the constraint's own | multiplies the cost. 0 switches the constraint off |
| `level` | None = the constraint's own | `"hard"`, `"medium"` or `"soft"` (or `Level.HARD`, ...). `"medium"` only where the use case has it. A reward cannot be hard, and a structural constraint (`level_flippable` false) keeps its level |
| `exponent` | 1.0 | > 0; makes large violations count more. Applied before the weight, and the sign is kept |
| `offset` | 0.0 | keyword-only; an amount in the unit of the raw cost |
| `clip` | True | keyword-only; how the offset works, below |

`exponent` and `offset` apply per unit (per vehicle, per employee, ...), or to the one total of a **global** constraint. Each guide says which its constraints are. For a raw cost `x`:

| | Formula | Example |
| --- | --- | --- |
| `clip=True` | `sign(x) * max(0, \|x\| - offset) ** exponent` | `TravelTimeCost(offset=10, exponent=3)`: only the part beyond 10 counts |
| `clip=False` | `(x - offset) ** exponent`, sign kept | `TravelTimeCost(offset=10, exponent=3, clip=False)`: below 10 it is a reward, and an idle vehicle counts too |

- `clip=False` with an offset raises `ValueError` on hard, because hard 0 must mean no violation.
- A negative offset with `clip=True` is a fixed charge per unit in use: `TravelTimeCost(offset=-60)` adds `x + 60` for a vehicle that drives and 0 for an idle one. It slows the search: in vehicle routing with 100 to 1,000 visits it ran about half the steps per second.
- **Picking a constraint twice** adds two instances, each with its own knobs: `[TravelTimeCost(exponent=2), TravelTimeCost(exponent=3)]` is `x**2 + x**3`. Two identical picks count twice.
- **Weight 0** adds nothing, and `constraint_costs()` still reports the raw cost. A unit constraint at weight 0 also costs the search no time.
- An empty list and an unknown name are errors.

**The medium level** sits between hard and soft (unassigned visits, stays, requests, tasks). In task assigning it is whole numbers like hard: contributions are rounded, `clip=False` with an offset is refused and a reward cannot take it.

**Names.** `VehicleCapacityCost` is the class in Python and C++, `vehicle_capacity_cost` its Python name and `vehicleCapacityCost` its C++ registry name. Each `constraints` module also has ready-made instances under the snake-case names.

**Reading them**

| Call | What it returns |
| --- | --- |
| `constraint_info()` | one row per constraint: `name`, `default_level`, `default_weight`, `level_flippable`, `reward`, `default_enabled` |
| `list_constraints()` | the names of all constraints, on or off by default, without `disruption_cost` |
| `constraint_costs(solution, constraints=None)` | the raw costs of each pick: `{key: {costs, weight, exponent, offset, clip, level, global, ...}}`. The second pick of a name has the key `name#2` |
| `constraints.score(costs, picks)` | the score of those raw costs under other picks, without solving |

Input fields that act only through a constraint: [Parameters and their costs](input-fields.md).

## Enterprise constraints

Some constraints are scored only by the Enterprise edition, the engine the optimaru API runs. You pick them like any other:

```python
import optimaru
from optimaru.vehicle_routing.constraints import (
    IncompatibleVisitsCost, MaxContinuousDrivingCost, get_constraints,
)

picks = [
    *get_constraints(),
    IncompatibleVisitsCost(pairs=[(0, 3), (2, 5)]),  # visits 0 and 3, 2 and 5 never share a vehicle
    MaxContinuousDrivingCost(max_driving_seconds=4.5 * 3600, min_rest_seconds=45 * 60),
]
optimaru.use_api()  # OPTIMARU_API_KEY, an account with the Enterprise edition
solution = optimaru.vehicle_routing.solve_request(request, constraints=picks)
```

- On this machine a solve, `constraint_costs()` and `score()` with one of them raise `optimaru.EnterpriseOnlyError`, a `ValueError`. The API answers an account without the Enterprise edition with the same message, as an `ApiError`.
- `constraints.enterprise_constraints()` lists them. `get_constraints()` and `constraint_info()` do not.
- They have the five knobs and parameters of their own, checked when you create them. `<Spec>.parameter_kinds()` says what each takes. An index is the position in the request's list; school timetabling names teachers, subjects and classes by id.
- A build that scores them adds their components through [the engine's extension point](build-extensions.md#constraints-beyond-the-default-assembly) and sets `scored_here` on their classes.

| Use case | Enterprise constraints |
| --- | --- |
| [Bin packing](use-cases/bin-packing/README.md#enterprise-constraints) | `allowed_bin_cost`, `bin_extra_capacity_cost`, `bin_load_balance_cost`, `bin_price_cost`, `item_group_split_cost`, `max_distinct_classes_per_bin_cost`, `max_items_per_bin_cost`, `min_bin_fill_cost`, `ship_alone_cost` |
| [Box sizing](use-cases/box-sizing/README.md#enterprise-constraints) | `min_box_fill_cost`, `allowed_box_cost`, `parcel_clearance_cost` |
| [Container loading](use-cases/container-loading/README.md#enterprise-constraints) | `center_of_gravity_height_cost`, `heavy_on_top_cost`, `preferred_orientation_cost`, `group_contiguity_cost`, `group_mixing_cost`, `max_containers_cost`, `used_height_cost`, `mixed_support_cost` |
| [Employee scheduling](use-cases/employee-scheduling/README.md#enterprise-constraints) | `backward_rotation_cost`, `identical_weekend_shift_cost`, `max_consecutive_nights_cost`, `max_consecutive_weekends_cost`, `max_distinct_locations_cost`, `max_total_minutes_cost`, `max_working_weekends_cost`, `min_consecutive_days_off_cost`, `min_senior_per_day_cost`, `min_total_minutes_cost`, `night_share_imbalance_cost`, `rolling_window_cost`, `shift_near_day_off_cost`, `shift_start_variation_cost`, `site_change_rest_cost`, `split_weekend_cost`, `undesired_shift_cost`, `weekend_share_imbalance_cost`, `weekly_continuous_rest_cost` |
| [Facility location](use-cases/facility-location/README.md#enterprise-constraints) | `max_open_facilities_cost`, `max_service_distance_cost`, `facility_utilization_balance_cost`, `required_facility_cost`, `min_open_facilities_cost` |
| [Maintenance scheduling](use-cases/maintenance-scheduling/README.md#enterprise-constraints) | `crew_workload_balance_cost`, `max_parallel_jobs_cost`, `preferred_crew_cost` |
| [Order picking](use-cases/order-picking/README.md#enterprise-constraints) | `priority_order_cost`, `trolley_workload_balance_cost`, `max_trolley_distance_cost`, `pick_zone_cost`, `max_orders_per_trolley_cost`, `trolley_weight_cost`, `max_picks_per_trolley_cost`, `trolley_mixing_cost`, `pick_precedence_cost`, `max_trolley_duration_cost`, `min_trolley_load_cost`, `order_deadline_cost`, `order_completion_time_cost` |
| [Pickup and delivery with time windows (PDPTW)](use-cases/pickup-delivery/README.md#enterprise-constraints) | `direct_shipment_cost`, `driver_consistency_cost`, `emission_cost`, `first_in_first_out_cost`, `incompatible_requests_cost`, `last_in_first_out_cost`, `max_continuous_driving_cost`, `max_ride_time_cost`, `max_route_distance_cost`, `max_waiting_time_cost`, `min_stops_cost`, `request_vehicle_cost`, `separate_vehicle_requests_cost`, `soft_deadline_cost`, `territory_cost`, `vehicle_overtime_cost`, `waiting_time_cost`, `workload_balance_cost` |
| [Project job scheduling](use-cases/project-job-scheduling/README.md#enterprise-constraints) | `resource_leveling_cost`, `project_deadline_cost`, `weighted_project_delay_cost`, `job_time_window_cost` |
| [School timetabling](use-cases/school-timetabling/README.md#enterprise-constraints) | `course_day_spread_cost`, `late_subject_cost`, `teacher_room_change_cost`, `teacher_max_days_cost`, `class_last_period_cost`, `teacher_daily_load_balance_cost`, `class_daily_periods_cost`, `teacher_min_daily_periods_cost`, `class_late_start_cost`, `teacher_interval_max_days_cost`, `class_interval_max_days_cost`, `teacher_max_span_cost`, `class_max_span_cost`, `teacher_max_gaps_cost`, `class_max_gaps_cost`, `teacher_lunch_break_cost`, `class_lunch_break_cost`, `teacher_gap_length_cost`, `teacher_split_days_cost`, `teacher_period_balance_cost`, `course_min_days_between_cost`, `course_same_period_cost`, `course_period_variety_cost`, `unintended_double_cost`, `course_pair_relation_cost`, `subject_daily_load_cost`, `subject_succession_cost`, `standby_teacher_cost`, `class_teacher_daily_cost`, `block_across_break_cost` |
| [Task assigning](use-cases/task-assigning/README.md#enterprise-constraints) | `employee_workload_balance_cost`, `preferred_employee_cost`, `forbidden_employee_cost`, `task_deadline_cost`, `max_tasks_per_employee_cost`, `task_group_split_cost`, `task_precedence_cost` |
| [Vehicle routing](use-cases/vehicle-routing/README.md#enterprise-constraints) | `deadhead_cost`, `direct_sequence_cost`, `driver_consistency_cost`, `emission_cost`, `fleet_makespan_cost`, `group_contiguity_cost`, `incompatible_visits_cost`, `last_in_first_out_cost`, `load_distance_cost`, `max_continuous_driving_cost`, `max_continuous_work_cost`, `max_route_distance_cost`, `max_time_in_vehicle_cost`, `max_vehicles_used_cost`, `max_visits_per_type_cost`, `max_waiting_time_cost`, `min_route_duration_cost`, `min_stops_cost`, `planned_arrival_deviation_cost`, `required_companion_cost`, `route_compactness_cost`, `soft_deadline_cost`, `synchronized_arrival_cost`, `territory_cost`, `vehicle_overtime_cost`, `visit_position_cost`, `visit_time_gap_cost`, `visit_vehicle_cost`, `waiting_time_cost`, `workload_balance_cost`, `zone_switch_cost` |
