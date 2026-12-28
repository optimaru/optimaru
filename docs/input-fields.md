# Parameters and their costs

Many input fields act only through a cost. A vehicle's `max_end_time` matters only because `vehicle_max_end_time_cost` charges the seconds past it. When you set such a field and your constraints leave out its cost, the solve is refused, so that the field is not ignored without notice:

```text
vehicle V1 sets max_end_time, but the constraints leave out vehicle_max_end_time_cost,
the cost that scores it: add one, or leave max_end_time at its default (0)
```

- To accept it, add one of the costs named, at weight 0 if you do not want it to count, or leave the field at its default.
- The check covers `solve_request` and `solve` with a pydantic model. A compiled problem is solved as given.
- Only a value other than the default is checked. So pickup and delivery's `max_stops=20` and school timetabling's `max_periods_per_day=6`, which already mean something, are not scored if you drop their cost.
- Not checked: required fields; durations, dates, places and quantities that every cost reads; rules the engine enforces whatever the constraints (fixed slots, the fixed partition, forbidden visits and requests); and fields with a further effect (routing `distances` and `demand`, `required_room_type`, a lot's `priority`, an option's `preference_cost`).

`models.parameter_uses(model)` lists the fields an input sets. The fields checked:

| Use case | Field (default) | Cost(s) |
| --- | --- | --- |
| assembly line balancing | `precedences` ([]) | `task_precedence_cost` |
| | `max_stations` (None) | `max_stations_cost` |
| | `same_station_groups` ([]) | `same_station_groups_cost` |
| | `different_station_pairs` ([]) | `different_station_pairs_cost` |
| | task `min_station` (0), `max_station` (None) | `task_station_bounds_cost` |
| | task `fixed_station` (None) | `fixed_task_stations_cost` |
| | task `forbidden_stations` ([]) | `forbidden_task_stations_cost` |
| bed allocation | department `minimum_age`, `maximum_age` (None) | `department_min_age_cost`, `department_max_age_cost` |
| | department `specialty_to_priority` ({}), stay `specialty` ("") | `department_specialty_cost` or `department_specialty_priority_cost` |
| | room `gender_limitation` (ANY_GENDER) | the gender cost of the value set |
| | room `equipment` ([]) | `required_patient_equipment_cost` or `preferred_patient_equipment_cost` |
| | stay `patient_required_equipment`, `patient_preferred_equipment` ([]) | `required_patient_equipment_cost`, `preferred_patient_equipment_cost` |
| | stay `patient_preferred_maximum_room_capacity` (None) | `preferred_max_room_capacity_cost` |
| bin packing | item `color` (None) | `color_conflict_cost` |
| | `conflicts` ([]) | `item_conflict_cost` |
| box sizing | box `max_weight` (None), `cost` (0.0) | `box_weight_cost`, `box_cost` |
| | box `required` (False) | `box_type_limit_cost` or `box_type_cost` |
| | `max_box_types` (None) | `box_type_limit_cost` |
| | box `dim_divisor` (None), parcel `zone` (None), `rate_tables` ([]) | `shipping_cost` |
| container loading | container `max_weight` (None) | `container_weight_cost` |
| | item `max_load_on_top` (None) | `stacking_load_cost` |
| | item `unload_order` (None), `manual_unload` (False), `unloading_policy` ("strict") | `unloading_order_cost` |
| | `stop_zones` ([]) | `stop_zone_cost` |
| | item `group` (None) | `group_split_cost` |
| | item `max_stack_layers`, `stack_group` (None), `stacking_rules` ([]) | `stacking_rule_cost` |
| | container `max_offset_length`, `max_offset_width` (None) | `balance_limit_cost` |
| | container `axle_groups` ([]), `tare_weight` (None) | `axle_load_cost` (a `tare_weight` with `rate_tables`: or `shipping_cost`) |
| | container `dim_divisor`, `zone` (None), `rate_tables` ([]) | `shipping_cost` |
| | item `priority` (1) | `unplaced_item_cost` or `optional_item_cost` |
| | item `optional` (False) | `optional_item_cost` |
| | item `segregation_class` (None), `segregation_rules` ([]) | `segregation_cost` |
| | group rule `all_or_none`, `single_container` (False) | `incomplete_group_cost`, `single_container_cost` |
| conference scheduling | talk `speakers`, tags, `audience_*`, `content_tags`, `language` ("en"), `favorite_count`, `crowd_control_risk`, `prerequisite_talks`, `mutually_exclusive_talks_tags`; speaker and room `unavailable_timeslots` and tag lists; room `capacity`, `talk_types`; timeslot tags; `minimum_consecutive_talks_pause_in_minutes` (30; 0 needs nothing) | the costs that read each field, listed in `_TALK_COSTS`, `_SPEAKER_COSTS`, `_ROOM_COSTS` and `_TIMESLOT_COSTS` of `conference_scheduling/models.py` |
| employee scheduling | shift `required_skill` ("") | `required_skill_cost` |
| | worker `unavailable_dates`, `undesired_dates`, `desired_dates` ([]) | `employee_unavailability_cost`, `undesired_day_cost`, `desired_day_cost` |
| | worker `desired_shifts` ([]) | `desired_shift_cost` (opt-in: not in the defaults) |
| facility location | consumer `distance_weight` (1.0) | `distance_from_facility_cost` |
| flight crew scheduling | assignment `required_skill` ("") | `required_skill_cost` |
| | employee `unavailable_days` ([]) | `employee_unavailability_cost` |
| knapsack | `resource_capacities`, item `resource_usage` ({}) | `resource_capacity_cost` |
| | `mandatory_items`, `forbidden_items` ([]) | `mandatory_items_cost`, `forbidden_items_cost` |
| | item `requires` ([]) | `item_dependency_cost` |
| | selection group `min_selected` (0), `max_selected` (None) | `selection_group_bounds_cost` |
| maintenance scheduling | job `min_start_date`, `max_end_date` (None) | `min_start_date_cost`, `max_end_date_cost` |
| | job `ideal_end_date` (None) | `before_ideal_end_date_cost` or `after_ideal_end_date_cost` |
| | job `tags` ([]) | `tag_conflict_cost` |
| max cut | `same_partition_pairs`, `different_partition_pairs` ([]) | their costs |
| | `min_partition_size`, `max_partition_size` (None) | `partition_size_bounds_cost` |
| meeting scheduling | room `capacity` (0) | `room_capacity_cost` or `larger_room_capacity_cost` |
| | meeting `required_attendees`, `preferred_attendees` ([]) | any of the attendance costs, `room_capacity_cost`, `room_change_cost` |
| pickup-delivery | vehicle `max_travel_time`, `max_route_duration`, `max_end_time` (0), `max_stops` (20; 0, no cap, needs nothing), `min_load_ratio`, `fixed_cost`, `max_route_radius_meters` (0), `pinned_stops` (0) | the matching vehicle cost, `pinned_stops_cost` |
| | request `order_time` (0), `required_vehicle`, `group` (None) | `squared_order_age_cost`, `required_vehicle_cost`, `request_group_cost` |
| | stop `max_end_time` (86400) | `max_end_time_cost` |
| | profile `preferred_requests` ([]) | `profile_preferred_request_cost` |
| project job scheduling | project `release_date`, `critical_path_duration` (0) | `project_delay_cost` |
| | resource `renewable` (True) set to False | `non_renewable_resource_capacity_cost` |
| quadratic assignment | `assignment_costs` (None) | `assignment_cost` |
| | `fixed_assignments` ({}), `forbidden_assignments` ([]) | `pinned_assignments_cost`, `forbidden_assignments_cost` |
| | `facility_demands`, `location_capacities` ({}) | `location_capacity_cost` |
| school timetabling | teacher and class `unavailable`, course `forbidden_slots` ([]) | `disallowed_slot_cost` |
| | teacher `max_periods_per_week` (None), `max_periods_per_day` (6) | `teacher_max_periods_cost` |
| | teacher `max_consecutive_periods` (4), `preferred_free_days` ([]) | `teacher_max_consecutive_periods_cost`, `teacher_free_day_cost` |
| | subject `avoided_periods`, `preferred_periods` ([]) | `avoided_period_cost`, `non_preferred_period_cost` |
| | course `max_periods_per_day` (1), `block_periods` (0 or 1) | `course_max_periods_per_day_cost`, `block_adjacency_cost` |
| semiconductor scheduling | machine `minimum_batch_size` (1) | `min_batch_size_cost` |
| | lot `max_cycle_time` (None), operation `max_queue_time` (None) | `max_cycle_time_cost`, `max_queue_time_cost` |
| sports league scheduling | match `classic_match`, round `weekend_or_holiday` (False) | `workday_classic_matches_cost` |
| | `distance_to_team` ([]) | any of the five hop costs |
| task assigning | task type `required_skills` ([]) | `required_skill_cost` |
| | task `priority` MAJOR or CRITICAL (MINOR) | `major_` / `critical_priority_task_end_time_cost` |
| tournament scheduling | `unavailability_penalties` ([]) | `team_unavailability_cost` |
| vehicle routing | vehicle `max_travel_time`, `max_route_duration`, `max_end_time`, `max_stops` (0), `min_load_ratio`, `fixed_cost`, `max_route_radius_meters` (0) | the matching vehicle cost |
| | vehicle `capacities`, visit `demands` ([]) | `vehicle_capacities_cost` |
| | vehicle `breaks` ([]) | `vehicle_break_cost` |
| | vehicle `unit_distance_cost` (1.0) | `travel_distance_cost` (in the defaults at weight 0, so give it a weight) |
| | visit `max_end_time` (86400), `time_windows` ([]), `unassigned_penalty_minutes` (-1) | `max_end_time_cost`, `max_end_time_cost`, `unassigned_visits_cost` |
| | visit `group` (None), `after` ([]) | `visit_group_cost`, `visit_order_cost` |
| | visit `picked_up_at` (None) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | visit `reload` (False) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | visit `backhaul` (False) | `vehicle_capacity_cost` or `vehicle_capacities_cost` |
| | vehicle `backhauls_last` (False) | `backhaul_order_cost` |
| | profile `preferred_visits` ([]) | `profile_preferred_visit_cost` |

Food packaging and order picking check nothing: every field a cost reads there is required. Some fields are read by nothing, so no constraint gives them an effect: food packaging's job `min_start_time` and `priority`, meeting scheduling's `entire_group_meeting`, school timetabling's `subject_ids`, `homeroom_class_id` and `grade`, and facility location's map corners.
