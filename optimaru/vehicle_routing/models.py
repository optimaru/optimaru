"""Pydantic request/response models for the vehicle-routing solver.

JSON-friendly in/out (snake_case fields, PascalCase classes):

    from optimaru.vehicle_routing.models import (DepotModel, RoutePlanRequest, RoutingInput,
                                    VehicleModel, VisitModel, solve_request)

    request = RoutePlanRequest(
        time_limit_seconds=2,
        model_input=RoutingInput(
            depots=[DepotModel(id="D", location=(37.5, 127.0))],
            vehicles=[VehicleModel(id="V1", capacity=10, start_depot="D")],
            visits=[VisitModel(id="A", demand=3, location=(37.51, 127.01),
                               min_start_time=8 * 3600, max_end_time=18 * 3600,
                               service_duration=600)],
        ),
    )
    solution = solve_request(request)
    print(solution.routes)          # {"V1": ["A"]}
    print(solution.score)           # "0hard/0medium/-...soft"

Times are integer seconds from a common day start; locations are
(latitude, longitude) pairs. A route starts at its vehicle's `start_depot` and
ends at its `end_depot`, or at its last visit when there is none (an open route).
Driving seconds and meters come from the vehicle's travel profile
(`RoutingInput.profiles`, dicts keyed by depot and visit ids); without one,
straight lines between the coordinates. A profile also names the visits its
vehicles may not serve (`forbidden_visits`) and those they are preferred for
(`preferred_visits`). A visit may give several `time_windows`, a vehicle extra
`capacities` (against the visits' `demands`) and its driver's `breaks`; the solution
reports where each route takes its breaks (`RouteSolution.breaks`). A visit's load may
be picked up at another visit of its group (`picked_up_at`) instead of at the depot:
a pickup-and-delivery order is two visits on one route.
"""

from typing import Annotated, Any

from pydantic import Field, model_validator

from .. import _api, _placements, _routing
from .._constraint import ParameterUse, is_set
from .._models import SolveRequest, StrictModel, apply_solver_parameters, move_libraries_of
from .._routing import (
    DEFAULT_PROFILE,
    MISSING_TRAVEL_VALUE,
    DepotModel,
    check_depots_and_profiles,
    check_profile_jobs,
    profile_job_rules,
    profile_matrices,
)
from .._solve import DisruptionReport, check_parameters, disruption_report
from . import _core
from .constraints import get_constraints

__all__ = [
    "DEFAULT_PROFILE",
    "MISSING_TRAVEL_VALUE",
    "BreakModel",
    "BreakStop",
    "DepotModel",
    "RoutePlanRequest",
    "RouteSolution",
    "RoutingInput",
    "TravelProfile",
    "VehicleMetrics",
    "VehicleModel",
    "VisitModel",
    "VisitStop",
    "disruption",
    "disruption_reference",
    "explain_request",
    "parameter_uses",
    "recommend_request",
    "route_breaks",
    "service_start",
    "solve_request",
    "to_plan",
    "vehicle_metrics",
    "with_initial_solution",
]


class TravelProfile(_routing.TravelProfile):
    """How a kind of vehicle drives (see `optimaru._routing.TravelProfile`), and which visits it takes."""

    forbidden_visits: list[str] = Field(
        default_factory=list,
        description=(
            "Ids of visits a vehicle on this profile may not serve: each one it serves costs "
            "`profile_forbidden_visit_cost` (hard), which every solve scores, listed or not. A "
            "visit no vehicle may serve stays unassigned."
        ),
    )
    preferred_visits: list[str] = Field(
        default_factory=list,
        description=(
            "Ids of visits that should go to a vehicle on this profile: each one served by a "
            "vehicle whose profile does not prefer it costs `profile_preferred_visit_cost` "
            "(soft). When a vehicle drives on the profile, the constraints of the solve must "
            "include that cost; a profile no vehicle drives on prefers nothing."
        ),
    )

    @model_validator(mode="after")
    def _check_visits(self):
        check_profile_jobs(self, "forbidden_visits", "preferred_visits")
        return self


class BreakModel(StrictModel):
    """A driver's break: it starts between ``earliest_start`` and ``latest_start`` and lasts ``duration``."""

    earliest_start: int = Field(description="Earliest start, in seconds from the day start.")
    latest_start: int = Field(description="Latest start, in seconds from the day start; not before earliest_start.")
    duration: int = Field(ge=0, description="Length of the break in seconds.")

    @model_validator(mode="after")
    def _check_window(self):
        if self.latest_start < self.earliest_start:
            raise ValueError(f"latest_start {self.latest_start} is before earliest_start {self.earliest_start}")
        return self


class VehicleModel(StrictModel):
    id: str = Field(description="Id of the vehicle, unique in the problem.")
    capacity: int = Field(ge=0, description="The most it carries, in the unit of the visits' `demand`.")
    start_depot: str = Field(description="Id of the depot the route starts at.")
    end_depot: str | None = Field(
        default=None,
        description=(
            "Id of the depot the route ends at, the start depot or another. None (the "
            "default) is an open route: it ends at its last visit, so no closing leg is "
            "driven or counted toward the route end time."
        ),
    )
    profile: str = Field(
        default=DEFAULT_PROFILE,
        description="Name of the travel profile in `RoutingInput.profiles` the vehicle drives on.",
    )
    departure_time: int = Field(default=0, description="When it leaves its start depot, in seconds from the day start.")
    max_travel_time: int = Field(default=0, ge=0, description="Most seconds of driving on its route; 0 is no limit.")
    max_route_duration: int = Field(
        default=0, ge=0, description="Most seconds from departure to the end of its route; 0 is no limit."
    )
    max_end_time: int = Field(
        default=0, ge=0, description="When its route has to be over, in seconds from the day start; 0 is no limit."
    )
    max_stops: int = Field(
        default=0, ge=0, description="Most visits on its route, reload stops not counted; 0 is no limit."
    )
    min_load_ratio: float = Field(
        default=0.0,
        ge=0.0,
        le=1.0,
        description="The share of `capacity` its load should reach when it is used; 0 is no target.",
    )
    fixed_cost: float = Field(default=0.0, ge=0.0, description="What using it at all costs (`vehicle_fixed_cost`).")
    max_route_radius_meters: float = Field(
        default=0.0,
        ge=0.0,
        description=(
            "How far from the start depot its visits may be, in meters as the crow flies (great-circle); 0 is no limit."
        ),
    )
    unit_distance_cost: float = Field(
        default=1.0,
        ge=0.0,
        allow_inf_nan=False,
        description=(
            "What one driving meter of this vehicle costs in `travel_distance_cost`: its raw cost is "
            "the route's meters times this. 1.0 (the default) counts the meters themselves; price a "
            "hired truck per meter and give owned ones 0, or weigh vehicle types against each other. "
            "It acts only through `travel_distance_cost` (opt-in, weight 0 by default); the reported "
            "`driving_meters` stay meters."
        ),
    )
    initial_route: list[str] = Field(
        default_factory=list,
        description=(
            "Visit ids this vehicle's route starts from. The solve keeps them as its "
            "starting point instead of constructing them, and places only what no "
            "route holds."
        ),
    )
    capacities: list[Annotated[int, Field(ge=0)]] = Field(
        default_factory=list,
        description=(
            "Extra capacity dimensions (weight, volume, ...) beside `capacity`, held against the "
            "visits' `demands` by `vehicle_capacities_cost` (hard). Every vehicle lists the same "
            "number; empty (the default) for none."
        ),
    )
    breaks: list[BreakModel] = Field(
        default_factory=list,
        description=(
            "The driver's breaks, in the order they are taken (`earliest_start` never decreases). "
            "The route takes each one inside its window where it can: while waiting at a visit "
            "when it fits there whole, otherwise before driving on, which moves the later "
            "arrivals. A break that starts after its `latest_start` costs `vehicle_break_cost` "
            "(hard); one whose `earliest_start` comes after the route has ended is not taken."
        ),
    )

    backhauls_last: bool = Field(
        default=False,
        description=(
            "A rear-loaded vehicle: in each trip (between the start and a reload stop, or between "
            "two reload stops) every `backhaul` visit comes after every visit that delivers a load "
            "from the depot, so nothing collected blocks what is still to be unloaded. A delivery "
            "is a visit that is no backhaul and no reload stop, has no `picked_up_at` and has some "
            "demand above 0; pickup-and-delivery visits and visits with nothing to unload may go "
            "anywhere. `backhaul_order_cost` (hard) counts each (backhaul, delivery) pair of a "
            "trip served backhaul first. False (the default): backhauls and deliveries mix "
            "freely, as on a side-opening vehicle."
        ),
    )

    @model_validator(mode="after")
    def _check_breaks(self):
        starts = [pause.earliest_start for pause in self.breaks]
        if starts != sorted(starts):
            raise ValueError(f"vehicle {self.id}: list the breaks in the order they are taken (by earliest_start)")
        return self


class VisitModel(StrictModel):
    id: str = Field(description="Id of the visit, unique in the problem.")
    location: tuple[float, float] = Field(description="Latitude and longitude.")
    demand: int = Field(default=1, ge=0, description="What the visit takes of the vehicle's `capacity`.")
    min_start_time: int = Field(
        default=0,
        description=(
            "The earliest the service starts, in seconds from the day start. A vehicle that comes before waits. "
            "Leave it at 0 when `time_windows` is given."
        ),
    )
    max_end_time: int = Field(
        default=24 * 3600,
        description=(
            "The latest that arrival + `service_duration` may be, in seconds from the day start "
            "(`max_end_time_cost`); a wait for `min_start_time` is not counted. "
            "Leave it at 86400 when `time_windows` is given."
        ),
    )
    service_duration: int = Field(default=0, ge=0, description="How long the service takes, in seconds.")
    name: str | None = Field(default=None, description="A name for people to read; no solve reads it.")
    unassigned_penalty_minutes: int = Field(
        default=-1,
        ge=-1,
        description=(
            "What leaving the visit out costs (`unassigned_visits_cost`); 0 is nothing. -1 (the default) is "
            "`service_duration` in whole minutes (0 for a reload stop), so a visit of less than a minute "
            "then costs nothing to leave out."
        ),
    )
    group: str | None = Field(
        default=None,
        description=(
            "A name shared by visits that are one job. The visits of a group ride one "
            "vehicle together, or all stay unassigned. None or an empty name is no group."
        ),
    )
    after: list[str] = Field(
        default_factory=list,
        description=(
            "Ids of visits of the same group that are served before this one on the route. "
            "Together these are a partial order on the group: visits it does not relate may "
            "be served in either order, and other visits may come in between."
        ),
    )
    time_windows: list[tuple[int, int]] = Field(
        default_factory=list,
        description=(
            "Several `[start, end]` windows in seconds, in time order and not overlapping, "
            "instead of `min_start_time` / `max_end_time` (leave those at their defaults). The "
            "visit is served in the first window whose end it can still meet (arrival + "
            "service <= end), waiting for that window to open; a visit that meets none is late "
            "against the last (`max_end_time_cost`). Empty (the default): the one window "
            "`[min_start_time, max_end_time]`."
        ),
    )
    demands: list[Annotated[int, Field(ge=0)]] = Field(
        default_factory=list,
        description=(
            "Demand in each of the vehicles' extra capacity dimensions (`capacities`), in "
            "their order; empty (the default) is 0 in each."
        ),
    )
    picked_up_at: str | None = Field(
        default=None,
        description=(
            "Id of the visit of its group, named in `after`, where this visit's load (`demand` "
            "and `demands`) is picked up; the vehicle carries it from there to this visit. None "
            "(the default): loaded at the depot. When some visit sets it, the capacity costs hold "
            "the most a route carries at any one point instead of its summed demand: the vehicle "
            "leaves with the loads of the visits not picked up on the route, drops each visit's "
            "load there and takes on the loads picked up there."
        ),
    )

    reload: bool = Field(
        default=False,
        description=(
            "A reload stop, usually at a depot's location: the vehicle unloads what it carries from "
            "the depot and takes on the loads of the visits up to its next reload stop (or the end "
            "of the route), so a route makes one trip more per reload stop it holds. The capacity "
            "costs then hold the most a route carries at any one point, which is per trip. A reload "
            "stop has no demand, no demands, no group, no `after` and no `picked_up_at`; it does not "
            "count toward a vehicle's `max_stops`, and it is optional: left off every route it "
            "costs nothing unless `unassigned_penalty_minutes` says otherwise. Its "
            "`service_duration` is the time to load. A reload stop serves one trip of one vehicle: for "
            "up to k trips per vehicle, give k - 1 reload stops per vehicle (kept to it, if need be, "
            "with a travel profile's `forbidden_visits`). Unused reload stops are not listed in the "
            "solution's `unassigned`."
        ),
    )

    backhaul: bool = Field(
        default=False,
        description=(
            "A backhaul (collection) visit: its load (`demand` and `demands`) is picked up here and "
            "carried to the end of its trip: the end depot, the next reload stop or, on an open "
            "route, the last stop. The capacity costs then hold the most a route carries at any one "
            "point, as with `picked_up_at`. A backhaul visit is no reload stop, has no "
            "`picked_up_at` and is no other visit's `picked_up_at`; it may be in a group. On a "
            "vehicle with `backhauls_last` it comes after the deliveries of its trip "
            "(`backhaul_order_cost`)."
        ),
    )

    @model_validator(mode="after")
    def _check_backhaul(self):
        if self.backhaul and (self.reload or self.picked_up_at is not None):
            raise ValueError(f"visit {self.id}: a backhaul visit is no reload stop and has no picked_up_at")
        return self

    @model_validator(mode="after")
    def _check_reload(self):
        if self.reload and (
            self.demand != 0 or any(self.demands) or self.group or self.after or self.picked_up_at is not None
        ):
            raise ValueError(
                f"visit {self.id}: a reload stop has demand 0 and no demands, group, after or picked_up_at"
            )
        return self

    @model_validator(mode="after")
    def _check_windows(self):
        if not self.time_windows:
            return self
        if self.min_start_time != 0 or self.max_end_time != 24 * 3600:
            raise ValueError(f"visit {self.id}: give time_windows or min_start_time / max_end_time, not both")
        for k, (start, end) in enumerate(self.time_windows):
            if end < start:
                raise ValueError(f"visit {self.id}: time window {k} ends before it starts")
            if k and start < self.time_windows[k - 1][1]:
                raise ValueError(f"visit {self.id}: time window {k} starts before the one before it ends")
        return self


class RoutingInput(StrictModel):
    depots: list[DepotModel] = Field(description="The places where routes start and end.")
    vehicles: list[VehicleModel] = Field(description="The fleet.")
    visits: list[VisitModel] = Field(description="The places to serve.")
    profiles: dict[str, TravelProfile] = Field(
        default_factory=dict,
        description=(
            "Travel profiles by name: driving seconds and meters between depots and visits, "
            "keyed by their ids, and the visits each profile's vehicles may not serve or are "
            "preferred for. Empty (the default): every vehicle drives straight lines between "
            "the coordinates and may serve any visit."
        ),
    )

    @model_validator(mode="after")
    def _unique_ids(self):
        for kind, items in (("vehicle", self.vehicles), ("visit", self.visits)):
            ids = [x.id for x in items]
            if len(ids) != len(set(ids)):
                raise ValueError(f"duplicate {kind} ids")
        check_depots_and_profiles(self.depots, (visit.id for visit in self.visits), self.vehicles, self.profiles)
        known = {visit.id for visit in self.visits}
        for name, profile in self.profiles.items():
            for field in ("forbidden_visits", "preferred_visits"):
                if unknown := sorted(set(getattr(profile, field)) - known):
                    raise ValueError(f"profile {name!r}: {field} names unknown visits {unknown[:10]}")
        self._check_initial_routes()
        self._check_groups()
        self._check_dimensions()
        return self

    def _check_dimensions(self) -> None:
        """Every vehicle lists as many capacities, and no visit more demands than that."""
        counts = {len(vehicle.capacities) for vehicle in self.vehicles}
        if len(counts) > 1:
            raise ValueError(f"vehicles list {sorted(counts)} capacities: every vehicle lists the same dimensions")
        dimensions = counts.pop() if counts else 0
        for visit in self.visits:
            if len(visit.demands) > dimensions:
                raise ValueError(
                    f"visit {visit.id} lists {len(visit.demands)} demands, more than the {dimensions} "
                    "capacities of the vehicles"
                )

    def _check_groups(self) -> None:
        """A visit comes after visits of its own group only, and the order has no cycle."""
        by_id = {visit.id: visit for visit in self.visits}
        for visit in self.visits:
            for earlier in visit.after:
                if earlier not in by_id:
                    raise ValueError(f"visit {visit.id}: `after` names an unknown visit {earlier!r}")
                if earlier == visit.id:
                    raise ValueError(f"visit {visit.id} comes after itself")
                if not visit.group or by_id[earlier].group != visit.group:
                    raise ValueError(f"visit {visit.id} comes after visit {earlier}, which is not in its group")
            if len(set(visit.after)) != len(visit.after):
                raise ValueError(f"visit {visit.id}: `after` names a visit twice")
            if visit.picked_up_at is not None and visit.picked_up_at not in visit.after:
                raise ValueError(
                    f"visit {visit.id}: picked_up_at {visit.picked_up_at!r} is not one of the visits in its `after`"
                )
            if visit.picked_up_at is not None and by_id[visit.picked_up_at].backhaul:
                raise ValueError(
                    f"visit {visit.id}: picked_up_at {visit.picked_up_at!r} is a backhaul visit, whose load "
                    "rides to the end of its trip"
                )
        # Every visit can be listed behind the ones it comes after, or there is a cycle.
        waiting = {visit.id: len(visit.after) for visit in self.visits}
        followers: dict[str, list[str]] = {}
        for visit in self.visits:
            for earlier in visit.after:
                followers.setdefault(earlier, []).append(visit.id)
        ready = [visit_id for visit_id, count in waiting.items() if count == 0]
        while ready:
            for follower in followers.get(ready.pop(), ()):
                waiting[follower] -= 1
                if waiting[follower] == 0:
                    ready.append(follower)
        if stuck := sorted(visit_id for visit_id, count in waiting.items() if count > 0):
            raise ValueError(f"the order of the visits has a cycle through {stuck}")

    def _check_initial_routes(self) -> None:
        known = {visit.id for visit in self.visits}
        seen: set[str] = set()
        for vehicle in self.vehicles:
            for visit_id in vehicle.initial_route:
                if visit_id not in known:
                    raise ValueError(f"vehicle {vehicle.id}: unknown visit {visit_id!r}")
                if visit_id in seen:
                    raise ValueError(f"vehicle {vehicle.id}: visit {visit_id!r} appears twice in the initial routes")
                seen.add(visit_id)


class RoutePlanRequest(SolveRequest):
    """The routing problem with the settings of one solve (see `SolveRequest` for those)."""

    model_input: RoutingInput = Field(description="The problem to solve.")


class VisitStop(StrictModel):
    visit_id: str = Field(description="Id of the visit.")
    arrival_time: int = Field(
        description=(
            "When the vehicle gets there, in seconds from the day start. Before the visit's window opens it waits."
        )
    )
    demand: int = Field(description="The visit's demand.")


class BreakStop(StrictModel):
    """A break a route takes."""

    break_index: int = Field(description="Which of the vehicle's `breaks` (index in its list).")
    start_time: int = Field(description="When the break starts, in seconds from the day start.")
    duration: int = Field(description="How long the break takes, in seconds.")
    position: int = Field(
        description=(
            "How many of the route's visits come before the break: it is taken between visit "
            "`position - 1` and visit `position` (before the first visit at 0, after the last at the "
            "route's length), while waiting at the latter or before driving to it."
        )
    )


class VehicleMetrics(StrictModel):
    """Per-vehicle figures derived from a finished route (post-processing).

    Nothing here is scored. The numbers are recomputed from the reported stop
    order and arrival times with the vehicle's travel profile.
    """

    stops: int = Field(default=0, description="Visits served, reload stops not counted.")
    trips: int = Field(default=0, description="The trips that serve at least one visit; 0 for an idle vehicle.")
    load: int = Field(default=0, description="The summed demand of its visits.")
    driving_seconds: int = Field(default=0, description="Seconds of driving, the way to the end depot included.")
    driving_meters: int = Field(default=0, description="Meters driven, the way to the end depot included.")
    departure_time: int = Field(description="The vehicle's `departure_time`.")
    end_time: int = Field(
        description=(
            "When the route ends, in seconds from the day start: the arrival at the end depot or, on an open "
            "route, the departure from the last visit, after its service and any break taken there. The "
            "`departure_time` of a vehicle that serves nothing."
        )
    )
    route_duration_seconds: int = Field(default=0, description="Seconds from `departure_time` to `end_time`.")
    waiting_seconds: int = Field(
        default=0, description="Seconds spent waiting for visits' windows to open, breaks taken meanwhile not counted."
    )
    service_seconds: int = Field(default=0, description="Seconds of service.")
    break_seconds: int = Field(default=0, description="Seconds of the breaks the route takes.")


class RouteSolution(StrictModel):
    routes: dict[str, list[VisitStop]] = Field(description="Vehicle id -> its stops, in order.")
    unassigned: list[str] = Field(
        default_factory=list, description="Ids of the visits left out; unused reload stops are not listed."
    )
    score: str = Field(
        description="The score as text, such as `0hard/0medium/-966soft`; the higher the better, hard first."
    )
    feasible: bool = Field(description="Whether no hard constraint is broken.")
    total_driving_seconds: int = Field(description="Seconds of driving of all vehicles.")
    total_driving_meters: int = Field(default=0, description="Meters driven by all vehicles.")
    vehicle_metrics: dict[str, VehicleMetrics] = Field(
        default_factory=dict, description="Vehicle id -> figures of its route."
    )
    breaks: dict[str, list[BreakStop]] = Field(
        default_factory=dict,
        description="Vehicle id -> the breaks its route takes, in order; vehicles that take none are left out.",
    )


def to_plan(model_input: RoutingInput) -> "_core.VehicleRoutePlan":
    """Build the C++ VehicleRoutePlan from the pydantic input.

    The locations are the depots, then the visits, in input order; each profile's
    dicts become square matrices over them (`profile_matrices`), and the engine
    fills what a profile does not give from the coordinates. The visit lists of
    the profiles the vehicles drive on become `ProfileVisits` entries, which each
    vehicle names by `profile_visits_index`."""
    locations = [_core.Location(*depot.location) for depot in model_input.depots]
    depot_index = {depot.id: i for i, depot in enumerate(model_input.depots)}
    profile_index, durations, distances = profile_matrices(
        model_input.profiles, [depot.id for depot in model_input.depots] + [visit.id for visit in model_input.visits]
    )
    visit_index = {visit.id: i for i, visit in enumerate(model_input.visits)}
    profile_visits, visits_index_of = profile_job_rules(
        model_input.profiles, model_input.vehicles, visit_index, "forbidden_visits", "preferred_visits"
    )
    vehicles = [
        _core.Vehicle(
            v.id,
            v.capacity,
            depot_index[v.start_depot],
            v.departure_time,
            v.max_travel_time,
            v.max_route_duration,
            v.max_end_time,
            v.max_stops,
            v.min_load_ratio,
            v.fixed_cost,
            v.max_route_radius_meters,
            -1 if v.end_depot is None else depot_index[v.end_depot],
            profile_index[v.profile],
            profile_visits_index,
            capacities=v.capacities,
            breaks=[_core.Break(b.earliest_start, b.latest_start, b.duration) for b in v.breaks],
            unit_distance_cost=v.unit_distance_cost,
            backhauls_last=v.backhauls_last,
        )
        for v, profile_visits_index in zip(model_input.vehicles, visits_index_of, strict=True)
    ]
    group_index: dict[str, int] = {}
    visits = []
    for visit in model_input.visits:
        locations.append(_core.Location(*visit.location))
        visits.append(
            _core.Visit(
                visit.id,
                visit.name or visit.id,
                len(locations) - 1,
                visit.demand,
                visit.min_start_time,
                visit.max_end_time,
                visit.service_duration,
                visit.unassigned_penalty_minutes,
                group_index.setdefault(visit.group, len(group_index)) if visit.group else -1,
                [visit_index[earlier] for earlier in visit.after],
                time_windows=visit.time_windows,
                demands=visit.demands,
                pickup_visit_index=-1 if visit.picked_up_at is None else visit_index[visit.picked_up_at],
                reload=visit.reload,
                backhaul=visit.backhaul,
            )
        )
    for vehicle, model in zip(vehicles, model_input.vehicles, strict=True):
        vehicle.visit_indices = [visit_index[visit_id] for visit_id in model.initial_route]
    # The pool stays empty on purpose. The constraints= path does not clear it,
    # so a visit parked there would be skipped by construction and stay unrouted.
    return _core.VehicleRoutePlan(
        "plan",
        locations,
        vehicles,
        visits,
        durations,
        distances,
        [_core.ProfileVisits(forbidden, preferred) for forbidden, preferred in profile_visits],
    )


def service_start(visit: "_core.Visit", arrival: int) -> int:
    """When service starts at ``visit`` on an arrival at ``arrival``: the engine's rule.

    At once inside the window, else when it opens; with several windows the first whose end the
    arrival still meets (arrival + service <= end), the last when it meets none."""
    windows = visit.time_windows
    if not windows:
        return max(arrival, visit.min_start_time)
    for start, end in windows:
        if arrival + visit.service_duration <= end:
            return max(arrival, start)
    return max(arrival, windows[-1][0])


def route_breaks(plan: "_core.VehicleRoutePlan") -> dict[str, list[BreakStop]]:
    """The breaks each route of a solved or scored plan takes (its derived break fields).

    A vehicle whose derived fields do not describe its breaks (a plan neither solved nor scored
    since its breaks were set) is left out."""
    out: dict[str, list[BreakStop]] = {}
    for vehicle in plan.vehicles:
        if not (len(vehicle.breaks) == len(vehicle.break_start_times) == len(vehicle.break_positions)):
            continue
        taken = [
            BreakStop(break_index=k, start_time=start, duration=pause.duration, position=position)
            for k, (pause, start, position) in enumerate(
                zip(vehicle.breaks, vehicle.break_start_times, vehicle.break_positions, strict=True)
            )
            if position >= 0
        ]
        if taken:
            out[vehicle.id] = taken
    return out


def vehicle_metrics(
    plan: "_core.VehicleRoutePlan",
    routes: dict[str, list[VisitStop]],
    breaks: dict[str, list[BreakStop]] | None = None,
) -> dict[str, VehicleMetrics]:
    """Post-process finished routes into per-vehicle figures.

    Works for any backend: it only needs the stop order, the arrival times and the breaks
    the backend reported (``breaks``; None reads them off the plan's last solve or score,
    `route_breaks`), and
    re-derives departures as ``service_start(visit, arrival) + service_duration``. A break
    taken after the last visit moves the route end.
    """
    if breaks is None:
        breaks = route_breaks(plan)
    visit_by_id = {visit.id: visit for visit in plan.visits}
    metrics: dict[str, VehicleMetrics] = {}
    for vehicle in plan.vehicles:
        stops = routes.get(vehicle.id, [])
        taken = breaks.get(vehicle.id, [])
        profile = vehicle.profile_index
        load = driving = meters = waiting = service = 0
        served = trips = 0
        open_trip = False  # a reload stop (or the start) with no visit after it yet
        previous = vehicle.start_location_index
        departure = vehicle.departure_time
        for stop in stops:
            visit = visit_by_id[stop.visit_id]
            if visit.reload:
                open_trip = True
            else:
                served += 1
                if open_trip or trips == 0:
                    trips += 1
                    open_trip = False
            load += visit.demand
            driving += plan.driving_time(previous, visit.location_index, profile)
            meters += plan.driving_distance(previous, visit.location_index, profile)
            start = service_start(visit, stop.arrival_time)
            waiting += start - stop.arrival_time
            service += visit.service_duration
            departure = start + visit.service_duration
            previous = visit.location_index
        for pause in taken:
            # A break taken while waiting at a visit is break time, not waiting.
            if pause.position < len(stops) and pause.start_time >= stops[pause.position].arrival_time:
                waiting -= pause.duration
        if stops:
            for pause in taken:
                if pause.position >= len(stops):
                    departure = max(departure, pause.start_time) + pause.duration
        if stops and vehicle.end_location_index >= 0:
            leg = plan.driving_time(previous, vehicle.end_location_index, profile)
            driving += leg
            meters += plan.driving_distance(previous, vehicle.end_location_index, profile)
            departure += leg
        metrics[vehicle.id] = VehicleMetrics(
            stops=served,
            trips=trips,
            load=load,
            driving_seconds=driving,
            driving_meters=meters,
            departure_time=vehicle.departure_time,
            end_time=departure,
            route_duration_seconds=departure - vehicle.departure_time,
            waiting_seconds=waiting,
            service_seconds=service,
            break_seconds=sum(pause.duration for pause in taken),
        )
    return metrics


# The parameters that act only through a cost: (model field, default, the costs that read it).
_VEHICLE_COSTS = (
    ("max_travel_time", 0, ("max_travel_time_cost",)),
    ("max_route_duration", 0, ("max_route_duration_cost",)),
    ("max_end_time", 0, ("vehicle_max_end_time_cost",)),
    ("max_stops", 0, ("max_stops_cost",)),
    ("min_load_ratio", 0.0, ("min_capacity_utilization_cost",)),
    ("fixed_cost", 0.0, ("vehicle_fixed_cost",)),
    ("max_route_radius_meters", 0.0, ("max_route_radius_cost",)),
    ("unit_distance_cost", 1.0, ("travel_distance_cost",)),
    ("capacities", [], ("vehicle_capacities_cost",)),
    ("breaks", [], ("vehicle_break_cost",)),
    ("backhauls_last", False, ("backhaul_order_cost",)),
)
_VISIT_COSTS = (
    ("max_end_time", 24 * 3600, ("max_end_time_cost",)),
    ("time_windows", [], ("max_end_time_cost",)),
    ("demands", [], ("vehicle_capacities_cost",)),
    ("unassigned_penalty_minutes", -1, ("unassigned_visits_cost",)),
    ("group", None, ("visit_group_cost",)),
    ("after", [], ("visit_order_cost",)),
    ("picked_up_at", None, ("vehicle_capacity_cost", "vehicle_capacities_cost")),
    ("reload", False, ("vehicle_capacity_cost", "vehicle_capacities_cost")),
    ("backhaul", False, ("vehicle_capacity_cost", "vehicle_capacities_cost")),
)


def parameter_uses(model_input: RoutingInput) -> list[ParameterUse]:
    """The parameters `model_input` sets away from their defaults that act only through a cost.

    `solve_request` refuses a selection that holds none of a parameter's costs
    (`optimaru._constraint.require_costs`). The table is in the use-case guide
    ("Parameters and their costs"). Forbidden visits are not here (their cost is always on), nor demand and profile
    distances (the solution reports the load and the driving meters from them, whatever the
    constraints)."""
    uses = []
    for vehicle in model_input.vehicles:
        for field, default, costs in _VEHICLE_COSTS:
            if is_set(getattr(vehicle, field), default):
                uses.append(ParameterUse(f"vehicle {vehicle.id}", field, default, costs))
    for visit in model_input.visits:
        for field, default, costs in _VISIT_COSTS:
            if is_set(getattr(visit, field), default):
                uses.append(ParameterUse(f"visit {visit.id}", field, default, costs))
    driven = {vehicle.profile for vehicle in model_input.vehicles}
    for name, profile in model_input.profiles.items():
        # A profile no vehicle drives on prefers nothing, so it asks for no cost.
        if profile.preferred_visits and name in driven:
            uses.append(ParameterUse(f"profile {name!r}", "preferred_visits", [], ("profile_preferred_visit_cost",)))
    return uses


def _scoring_constraints(request: RoutePlanRequest, plan, constraints):
    """The constraints `solve_request` would score ``request`` on (None = the defaults)."""
    constraints = check_parameters(
        parameter_uses(request.model_input),
        constraints,
        get_constraints,
        lambda picks: _core.constraint_costs(plan, picks),
    )
    return constraints


@_api.request_solve("vehicle-routing", "RouteSolution")
def solve_request(request: RoutePlanRequest, *, constraints=None) -> RouteSolution:
    """Solve a routing request end-to-end and return the pydantic solution.

    A parameter set away from its default whose costs the constraints leave out is refused
    with ValueError (`parameter_uses`): the solve would not score it."""
    plan = to_plan(request.model_input)
    constraints = check_parameters(
        parameter_uses(request.model_input),
        constraints,
        get_constraints,
        lambda picks: _core.constraint_costs(plan, picks),
        reference=lambda solution: disruption_reference(request, solution),
    )

    cfg = _core.SolverConfig()
    cfg.stop.time_limit_seconds = request.time_limit_seconds
    cfg.run.random_seed = request.random_seed
    cfg.run.parallel_solver_count = request.parallel_solver_count
    cfg.run.full_assert = request.full_assert
    apply_solver_parameters(cfg, request.solver_parameters)
    cfg.custom_moves = move_libraries_of(request)
    if request.stop_at_first_feasible:
        # Hard 0: -(2**63) on medium/soft is "no floor" (the engine compares hard only).
        cfg.stop.target_score = (0, -(2**63), -(2**63))
    solver = _core.Solver(cfg)
    if constraints is None:
        # Solver.solve scores on the default constraints, as get_constraints() lists them.
        solver.solve(plan)
    else:
        solver.solve_with_constraints(plan, constraints)

    routes: dict[str, list[VisitStop]] = {}
    assigned: set[str] = set()
    visits = plan.visits  # read once: each read copies the whole list out of the engine
    for vehicle in plan.vehicles:
        stops = []
        for i in vehicle.visit_indices:
            visit = visits[i]
            stops.append(
                VisitStop(
                    visit_id=visit.id,
                    arrival_time=visit.arrival_time,
                    demand=visit.demand,
                )
            )
            assigned.add(visit.id)
        routes[vehicle.id] = stops
    breaks = route_breaks(plan)
    metrics = vehicle_metrics(plan, routes, breaks)

    score = plan.score
    return RouteSolution(
        routes=routes,
        unassigned=[v.id for v in visits if v.id not in assigned and not v.reload],
        score=str(score),
        feasible=score.is_feasible(),
        total_driving_seconds=sum(m.driving_seconds for m in metrics.values()),
        total_driving_meters=sum(m.driving_meters for m in metrics.values()),
        vehicle_metrics=metrics,
        breaks=breaks,
    )


def with_initial_solution(problem: RoutePlanRequest, solution: RouteSolution | dict[str, Any]) -> RoutePlanRequest:
    """Return a copy of `problem` whose search starts from `solution`.

    `solution` is what `solve_request` returned, as the model or as its JSON
    dict. Each vehicle's `initial_route` becomes the visit ids of its route
    there, replacing what `problem` had; a vehicle the solution leaves out
    starts empty. Vehicles and visits are matched by id.

    Visits in no route, `unassigned` ones included, are placed by construction.
    A solution that routes every visit is the exact starting point. Raises
    ValueError on an unknown vehicle or visit, or a visit routed twice.
    """
    routes = RouteSolution.model_validate(solution).routes
    if unknown := routes.keys() - {vehicle.id for vehicle in problem.model_input.vehicles}:
        raise ValueError(f"unknown vehicle {sorted(unknown)}")
    data = problem.model_dump()
    for vehicle in data["model_input"]["vehicles"]:
        vehicle["initial_route"] = [stop.visit_id for stop in routes.get(vehicle["id"], [])]
    return RoutePlanRequest.model_validate(data)


def disruption(
    request: RoutePlanRequest, solution: RouteSolution | dict[str, Any], reference: RouteSolution | dict[str, Any]
) -> DisruptionReport:
    """How far `solution` moved from `reference`, two solutions of `request` matched by vehicle and visit id.

    ``changed`` is the visits on another vehicle than in `reference`, or now unassigned (what
    `DisruptionCost` counts), ``by_unit`` the same by the vehicle id they left, and ``reordered``
    the visits whose predecessor on their route changed. `reference` may be a plan of an earlier
    request (`disruption_reference`)."""
    from .constraints import DisruptionCost

    plan = to_plan(with_initial_solution(request, solution).model_input)
    earlier = disruption_reference(request, reference)
    units = [vehicle.id for vehicle in request.model_input.vehicles] + ["(unassigned)"]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)


def disruption_reference(
    request: RoutePlanRequest, reference: RouteSolution | dict[str, Any]
) -> "_core.VehicleRoutePlan":
    """The reference of a ``DisruptionCost`` pick on `request`: `reference` (a solution of an earlier
    request, or its JSON) as the engine reads it, matched by vehicle and visit id.

    What the request no longer has drops out: the route of a vehicle it does not list, and visits it
    does not list. Visits the reference does not route (new ones, or unassigned there) never count.
    ``solve_request`` calls it for a ``DisruptionCost`` reference given as a solution."""
    routes = RouteSolution.model_validate(reference).routes
    vehicles = {vehicle.id for vehicle in request.model_input.vehicles}
    visits = {visit.id for visit in request.model_input.visits}
    known = {
        vehicle: [stop.visit_id for stop in stops if stop.visit_id in visits]
        for vehicle, stops in routes.items()
        if vehicle in vehicles
    }
    data = request.model_dump()
    for vehicle in data["model_input"]["vehicles"]:
        vehicle["initial_route"] = known.get(vehicle["id"], [])
    return to_plan(RoutePlanRequest.model_validate(data).model_input)


def recommend_request(
    request: RoutePlanRequest, visit_id: str, *, top: int = 5, constraints=None
) -> list[dict[str, Any]]:
    """The best ``top`` places for one visit in the request's routes, best first, as JSON values.

    The routes are the vehicles' ``initial_route`` (`with_initial_solution` writes a solved
    plan into them); a visit in no route is unassigned. Each row is
    `optimaru.vehicle_routing.recommend_placements`'s: ``"list"`` (the vehicle id),
    ``"positions"`` (where the visit goes in its route), ``"score"`` (as a string),
    ``"score_change"`` ([hard, medium, soft]) and ``"constraints"``. ``constraints`` picks the
    cost function as for `solve_request`, with the same parameter check; None scores what
    `solve_request` would. Local and read-only: never sent to the optimaru API. A visit in a
    group of several, or a reload stop, is refused with ValueError.
    """
    plan = to_plan(request.model_input)
    constraints = _scoring_constraints(request, plan, constraints)
    return _placements.as_json(_core.recommend_placements(plan, visit_id, top=top, constraints=constraints))


def explain_request(request: RoutePlanRequest, *, constraints=None) -> dict[str, Any]:
    """What each routed visit costs and what keeps each unassigned one out, as JSON values.

    `optimaru.vehicle_routing.explain_placements` on the request's routes (the vehicles'
    ``initial_route``): a routed visit's row is the plan with it unassigned, an unassigned
    one's its best place and the constraints in the way (``"blocked_by"``); visits in a group
    of several are listed under ``"skipped"``. Local and read-only.
    """
    plan = to_plan(request.model_input)
    constraints = _scoring_constraints(request, plan, constraints)
    return _placements.as_json(_core.explain_placements(plan, constraints=constraints))
