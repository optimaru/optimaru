"""Order picking as pydantic models: an `OrderPickingRequest` in, an `OrderPickingResponse` out::

    from optimaru.order_picking.models import (LocationModel, OrderModel,
                                      OrderPickingRequest, ProductModel,
                                      TrolleyModel, solve_request)

    request = OrderPickingRequest(
        time_limit_seconds=2,
        trolleys=[TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000,
                               location=LocationModel(column="A", shelving_row=1,
                                                      side="LEFT", row=0))],
        orders=[OrderModel(id="order1", items=[
            ProductModel(id="p0", name="Milk Brick", volume=1232,
                         location=LocationModel(column="D", shelving_row=1,
                                                side="RIGHT", row=4)),
        ])],
    )
    solution = solve_request(request)
    print(solution.routes)                  # {"1": [stops...]}
    print(solution.distance_by_trolley)     # {"1": meters}

The request has one of two kinds of layout; a location of the other kind is refused:

- A grid of shelvings (the default). A location is a `LocationModel`. `warehouse` (`WarehouseModel`) gives the
  size of the grid.
- Named locations: `locations` lists the ids and `distances` the meters from one to another. Every `location` of
  a trolley or an order item is then one of those ids::

      OrderPickingRequest(
          locations=["dock", "aisle-1", "aisle-2"],
          distances={"dock": {"aisle-1": 12, "aisle-2": 20}, "aisle-1": {"aisle-2": 9}},
          trolleys=[TrolleyModel(id="1", bucket_count=4, bucket_capacity=48000, location="dock")],
          orders=[OrderModel(id="order1", items=[ProductModel(id="p0", volume=1232, location="aisle-2")])],
      )
"""

from typing import Any, Literal

from pydantic import Field, model_serializer, model_validator

from .. import _api
from .._constraint import ParameterUse
from .._models import SolveRequest, StrictModel, apply_solver_parameters, move_libraries_of
from .._solve import FIRST_FEASIBLE_LIMIT, DisruptionReport, compile_references, disruption_report, solve_in_place
from . import _core
from .constraints import DisruptionCost, get_constraints

__all__ = [
    "LocationModel",
    "OrderModel",
    "OrderPickingRequest",
    "OrderPickingResponse",
    "PickStop",
    "ProductModel",
    "TrolleyModel",
    "WarehouseModel",
    "disruption",
    "disruption_reference",
    "parameter_uses",
    "solve_request",
    "to_solution",
    "with_initial_solution",
]


def _pick_task_id(order_id: str, item_position: int) -> str:
    return f"{order_id}-{item_position}"


#: The limits of a layout, from the engine (`Warehouse` in op/model/domain.hpp).
_MAX_COLUMN_COUNT: int = _core.Warehouse.MAX_COLUMN_COUNT  # 18278: A..ZZZ
_MAX_SHELVING_ROW_COUNT: int = _core.Warehouse.MAX_SHELVING_ROW_COUNT  # 10000
_MAX_SHELVING_SIZE: int = _core.Warehouse.MAX_SHELVING_SIZE  # 1000: width, height and padding, meters
_MAX_DISTANCE: int = _core.Warehouse.MAX_DISTANCE  # 1000000 meters
#: The most named locations of a request, half of `Warehouse.MAX_LOCATIONS`: the table goes through JSON and
#: Python lists first, and at 2048 locations that is already a body of 34 to 68 MB.
_MAX_REQUEST_LOCATIONS = 2048
assert _MAX_REQUEST_LOCATIONS <= _core.Warehouse.MAX_LOCATIONS


def _column_index(letters: str) -> int:
    """The 0-based column of its letters: A = 0, Z = 25, AA = 26."""
    index = 0
    for letter in letters:
        index = index * 26 + ord(letter) - ord("A") + 1
    return index - 1


def _column_letters(index: int) -> str:
    """The letters of a 0-based column."""
    letters = ""
    while index >= 0:
        letters = chr(ord("A") + index % 26) + letters
        index = index // 26 - 1
    return letters


class LocationModel(StrictModel):
    """A location of a grid warehouse: the shelving, by column letters (A, ..., Z, AA, ...) and shelving row (1..),
    its side and the row on it (0..shelving height).

    The request checks that it is inside its grid (`OrderPickingRequest.warehouse`; by default columns A..E,
    shelving rows 1..3, rows 0..10).
    """

    column: str = Field(
        pattern=r"^[A-Z]{1,3}$",
        description="The shelving column, in letters as spreadsheets write columns: A, B, ..., Z, AA, AB, ...",
    )
    shelving_row: int = Field(ge=1, description="The shelving row, from 1.")
    side: Literal["LEFT", "RIGHT"]
    row: int = Field(ge=0, description="Meters from the top edge of the shelving, 0..shelving_height.")

    def to_core(self) -> "_core.WarehouseLocation":
        return _core.WarehouseLocation(
            column=_column_index(self.column),
            shelving_row=self.shelving_row - 1,
            side=_core.Side.LEFT if self.side == "LEFT" else _core.Side.RIGHT,
            row=self.row,
        )

    @classmethod
    def from_core(cls, location: "_core.WarehouseLocation") -> "LocationModel":
        return cls(
            column=_column_letters(location.column),
            shelving_row=location.shelving_row + 1,
            side="LEFT" if location.side == _core.Side.LEFT else "RIGHT",
            row=location.row,
        )


class WarehouseModel(StrictModel):
    """The size of a grid warehouse. The defaults are the grid of a request without one.

    `column_count` columns (A, B, ...) by `shelving_row_count` rows (1, 2, ...) of shelvings, each
    `shelving_width` wide and `shelving_height` tall, with `shelving_padding` meters of corridor between
    neighbors, all in whole meters.
    """

    column_count: int = Field(default=5, ge=1, le=_MAX_COLUMN_COUNT)
    shelving_row_count: int = Field(default=3, ge=1, le=_MAX_SHELVING_ROW_COUNT)
    shelving_width: int = Field(default=2, ge=1, le=_MAX_SHELVING_SIZE, description="meters")
    shelving_height: int = Field(
        default=10, ge=1, le=_MAX_SHELVING_SIZE, description="meters; also the last row of a shelving side"
    )
    shelving_padding: int = Field(default=3, ge=1, le=_MAX_SHELVING_SIZE, description="meters")

    def to_core(self) -> "_core.Warehouse":
        return _core.Warehouse(
            column_count=self.column_count,
            shelving_row_count=self.shelving_row_count,
            shelving_width=self.shelving_width,
            shelving_height=self.shelving_height,
            shelving_padding=self.shelving_padding,
        )


#: Where a trolley parks or a product is stored: a grid location, or the id of a named location.
Location = LocationModel | str


class ProductModel(StrictModel):
    """One order item: a product at a warehouse location. It is picked as a whole."""

    id: str
    volume: int = Field(gt=0, description="cm3")
    location: Location = Field(
        description="A grid location, or the id of one of the request's `locations` when it has them."
    )
    name: str | None = None


class OrderModel(StrictModel):
    id: str
    items: list[ProductModel] = Field(min_length=1)


class TrolleyModel(StrictModel):
    id: str
    bucket_count: int = Field(ge=0)
    bucket_capacity: int = Field(gt=0, description="cm3")
    location: Location = Field(
        description=(
            "Where the trolley's walk starts and ends: a grid location, or the id of one of the "
            "request's `locations` when it has them."
        )
    )
    initial_route: list[str] = Field(
        default_factory=list,
        description=(
            'Pick task ids ("<order>-<item position>") this trolley\'s route starts '
            "from. The solve keeps them as its starting point instead of constructing "
            "them, and places only what no route holds."
        ),
    )


_NO_DISTANCES: dict[str, int] = {}


def _check_distances(locations: list[str], distances: dict[str, dict[str, int]]) -> None:
    """Raises ValueError unless `distances` is a table over `locations`: known ids, distances 0..1,000,000, 0 from
    a location to itself, and a distance at least one way for every pair.

    It only reads what is given, so an incomplete table over many locations is refused quickly.
    """
    known = set(locations)
    given = 0  # ordered pairs of two different locations
    both_ways = 0  # of those, the pairs given in both directions, counted once
    for start, row in distances.items():
        if start not in known:
            raise ValueError(f"distances: unknown location {start!r}")
        for end, meters in row.items():
            if end not in known:
                raise ValueError(f"distances from {start!r}: unknown location {end!r}")
            if not 0 <= meters <= _MAX_DISTANCE:
                raise ValueError(f"distance from {start!r} to {end!r} must be 0..{_MAX_DISTANCE}, not {meters}")
            if start == end:
                if meters != 0:
                    raise ValueError(f"distance from {start!r} to itself must be 0, not {meters}")
                continue
            given += 1
            # A pair given both ways is in `given` twice; the comparison of the ids counts it here once.
            if start < end and start in distances.get(end, _NO_DISTANCES):
                both_ways += 1
    # `given - both_ways` pairs of the n (n - 1) / 2 have a distance.
    missing = len(locations) * (len(locations) - 1) // 2 - (given - both_ways)
    if not missing:
        return
    shown: list[str] = []
    for i, a in enumerate(locations):
        row = distances.get(a, _NO_DISTANCES)
        for j in range(i + 1, len(locations)):
            b = locations[j]
            if b not in row and a not in distances.get(b, _NO_DISTANCES):
                shown.append(f"{a!r} and {b!r}")
                if len(shown) == 5:
                    break
        if len(shown) == 5:
            break
    more = f" (and {missing - 5} more pairs)" if missing > 5 else ""
    raise ValueError(f"distances: no distance between {', '.join(shown)}{more}")


def _distance_rows(locations: list[str], distances: dict[str, dict[str, int]]) -> list[list[int]]:
    """The square table of `distances` over `locations`, row = from, column = to. A pair given one way only is as
    long the other way.

    `_check_distances` accepted the table when the request was validated. For a request changed since, a missing
    pair raises ValueError here and a distance out of range in `Warehouse`.
    """
    rows = []
    for start in locations:
        given = distances.get(start, _NO_DISTANCES)
        row = []
        for end in locations:
            meters = 0 if start == end else given.get(end)
            if meters is None:
                meters = distances.get(end, _NO_DISTANCES).get(start)
                if meters is None:
                    raise ValueError(f"distances: no distance between {start!r} and {end!r}")
            row.append(meters)
        rows.append(row)
    return rows


class OrderPickingRequest(SolveRequest):
    """The trolleys and orders with the settings of one solve (see `SolveRequest`).

    The layout is a grid (`warehouse` gives its size), or the named locations of `locations` and `distances`.
    """

    warehouse: WarehouseModel | None = Field(
        default=None,
        description=(
            "The size of the grid the locations are in. Omitted: 5 columns (A..E) x 3 shelving rows, "
            "shelvings 2 m x 10 m, 3 m apart. Not with `locations`."
        ),
    )
    locations: list[str] | None = Field(
        default=None,
        min_length=1,
        max_length=_MAX_REQUEST_LOCATIONS,
        description=(
            "Ids of the named locations of a warehouse that is not a grid, at most 2048. With them, "
            "`distances` is required, and every `location` of a trolley or an order item is one of "
            "these ids."
        ),
    )
    distances: dict[str, dict[str, int]] | None = Field(
        default=None,
        description=(
            "Walking distances between the `locations`, whole meters: {from id: {to id: meters}}. "
            "A location is 0 from itself. The table may be asymmetric; a pair given one way only is "
            "as long the other way, and a pair of `locations` given neither way is refused."
        ),
    )
    trolleys: list[TrolleyModel] = Field(min_length=1)
    orders: list[OrderModel] = Field(min_length=1)

    @model_serializer(mode="wrap")
    def _without_a_layout_left_out(self, handler):
        """Leaves the three layout fields out of the dump when the request does not set them, so that an API that
        does not know them accepts it.

        No return annotation: with one, the JSON schema of the dump would be that type and lose the model's
        fields.
        """
        data = handler(self)
        for name in ("warehouse", "locations", "distances"):
            if data.get(name) is None:
                data.pop(name, None)
        return data

    @model_validator(mode="after")
    def _one_layout(self):
        places = [(f"trolley {t.id}", t.location) for t in self.trolleys]
        places += [(f"order {o.id}, item {item.id}", item.location) for o in self.orders for item in o.items]
        if self.locations is None:
            if self.distances is not None:
                raise ValueError("distances needs locations: the ids of the places it measures between")
            grid = self.warehouse or WarehouseModel()
            last_column = _column_letters(grid.column_count - 1)
            for owner, place in places:
                if isinstance(place, str):
                    raise ValueError(
                        f"{owner}: location {place!r} is an id, and the request has no locations. A grid "
                        "location is {column, shelving_row, side, row}; a request uses one kind of layout"
                    )
                if _column_index(place.column) >= grid.column_count:
                    raise ValueError(
                        f"{owner}: column {place.column!r} is outside the warehouse's columns A..{last_column}"
                    )
                if place.shelving_row > grid.shelving_row_count:
                    raise ValueError(
                        f"{owner}: shelving_row {place.shelving_row} is outside the warehouse's shelving rows "
                        f"1..{grid.shelving_row_count}"
                    )
                if place.row > grid.shelving_height:
                    raise ValueError(
                        f"{owner}: row {place.row} is outside a shelving side's rows 0..{grid.shelving_height}"
                    )
            return self
        if self.warehouse is not None:
            raise ValueError(
                "warehouse sizes a grid and locations names the places of a warehouse that is not one: "
                "a request uses one kind of layout"
            )
        if self.distances is None:
            raise ValueError("locations needs distances: the meters between them")
        if len(self.locations) != len(set(self.locations)):
            raise ValueError("duplicate location ids")
        known = set(self.locations)
        for owner, place in places:
            if not isinstance(place, str):
                raise ValueError(
                    f"{owner}: a grid location in a request with locations. Its location is one of their "
                    "ids; a request uses one kind of layout"
                )
            if place not in known:
                raise ValueError(f"{owner}: unknown location {place!r}")
        _check_distances(self.locations, self.distances)
        return self

    @model_validator(mode="after")
    def _unique_ids(self):
        for kind, ids in (
            ("trolley", [t.id for t in self.trolleys]),
            ("order", [o.id for o in self.orders]),
        ):
            if len(ids) != len(set(ids)):
                raise ValueError(f"duplicate {kind} ids")
        known = {_pick_task_id(o.id, i) for o in self.orders for i in range(len(o.items))}
        seen: set[str] = set()
        for trolley in self.trolleys:
            for task_id in trolley.initial_route:
                if task_id not in known:
                    raise ValueError(f"trolley {trolley.id}: unknown pick task {task_id!r}")
                if task_id in seen:
                    raise ValueError(f"trolley {trolley.id}: pick task {task_id!r} appears twice in the initial routes")
                seen.add(task_id)
        return self


class PickStop(StrictModel):
    pick_task_id: str
    order_id: str
    product_name: str
    volume: int
    location: Location  # as the request gave it: a grid location, or the id of a named one


class OrderPickingResponse(StrictModel):
    routes: dict[str, list[PickStop]]  # trolley id -> ordered stops
    distance_by_trolley: dict[str, int]  # meters, incl. the return leg
    unassigned: list[str] = Field(default_factory=list)  # pick task ids
    score: str
    feasible: bool
    total_distance: int  # meters
    order_split_count: int  # (order, trolley) pairs = sum over orders of the distinct trolleys carrying it


def _to_warehouse(request: OrderPickingRequest) -> "_core.Warehouse":
    """The engine's layout of the request. Raises ValueError for a table that a change since the validation broke."""
    if request.locations is not None:
        return _core.Warehouse.from_distances(
            request.locations, _distance_rows(request.locations, request.distances or {})
        )
    return (request.warehouse or WarehouseModel()).to_core()


def to_solution(request: OrderPickingRequest) -> "_core.OrderPickingSolution":
    """The engine object of the request, with one pick task per order item (ids "<order>-<i>")."""
    warehouse = _to_warehouse(request)
    named = {name: warehouse.location(name) for name in request.locations or ()}

    def place(location: Location) -> "_core.WarehouseLocation":
        if not isinstance(location, str):
            return location.to_core()
        if location not in named:  # a request changed after it was validated
            raise ValueError(f"unknown location {location!r}")
        return named[location]

    orders = [_core.Order(o.id) for o in request.orders]
    pick_tasks = []
    for order_index, order in enumerate(request.orders):
        for i, item in enumerate(order.items):
            pick_tasks.append(
                _core.PickTask(
                    id=_pick_task_id(order.id, i),
                    order_index=order_index,
                    volume=item.volume,
                    location=place(item.location),
                    product_name=item.name or item.id,
                )
            )
    trolleys = [_core.Trolley(t.id, t.bucket_count, t.bucket_capacity, place(t.location)) for t in request.trolleys]
    task_index = {task.id: i for i, task in enumerate(pick_tasks)}
    for trolley, model in zip(trolleys, request.trolleys):
        trolley.pick_task_indices = [task_index[task_id] for task_id in model.initial_route]
    return _core.OrderPickingSolution(orders, trolleys, pick_tasks, warehouse)


def parameter_uses(request: OrderPickingRequest) -> list[ParameterUse]:
    """The parameters `request` sets that act only through a cost. There are none: every field a cost reads is
    required, `initial_route` is only a start, and the response reports the meters walked whatever the
    constraints.
    """
    return []


@_api.request_solve("order-picking", "OrderPickingResponse")
def solve_request(request: OrderPickingRequest, *, constraints=None) -> OrderPickingResponse:
    """Solve the request and return the routes and travel distance per trolley."""
    if constraints is not None:
        constraints = compile_references(constraints, lambda plan: disruption_reference(request, plan))
        constraints = get_constraints(constraints)
    solution = to_solution(request)
    config = _core.SolverConfig()
    config.stop.time_limit_seconds = request.time_limit_seconds
    config.run.random_seed = request.random_seed
    config.run.parallel_solver_count = request.parallel_solver_count
    config.run.full_assert = request.full_assert
    apply_solver_parameters(config, request.solver_parameters)
    config.custom_moves = move_libraries_of(request)
    if request.stop_at_first_feasible:
        config.stop.target_score = FIRST_FEASIBLE_LIMIT
    solve_in_place(_core.Solver(config), solution, constraints)

    routes: dict[str, list[PickStop]] = {}
    distance_by_trolley: dict[str, int] = {}
    assigned: set[int] = set()
    pick_tasks, orders = (
        solution.pick_tasks,
        solution.orders,
    )  # read once: each read copies the whole list out of the engine
    for trolley_index, trolley in enumerate(solution.trolleys):
        stops = []
        for pick_index in trolley.pick_task_indices:
            assigned.add(pick_index)
            task = pick_tasks[pick_index]
            stops.append(
                PickStop(
                    pick_task_id=task.id,
                    order_id=orders[task.order_index].id,
                    product_name=task.product_name,
                    volume=task.volume,
                    location=(
                        LocationModel.from_core(task.location)
                        if solution.warehouse.is_grid
                        else solution.warehouse.location_id(task.location)
                    ),
                )
            )
        routes[trolley.id] = stops
        distance_by_trolley[trolley.id] = _core.distance_to_travel(solution, trolley_index)

    # From the raw costs of the default constraints: the meters are the walks out and back, the split count the
    # (order, trolley) pairs.
    raw = _core.constraint_costs(solution)
    return OrderPickingResponse(
        routes=routes,
        distance_by_trolley=distance_by_trolley,
        unassigned=[task.id for i, task in enumerate(pick_tasks) if i not in assigned],
        score=str(solution.score),
        feasible=solution.score.is_feasible(),
        total_distance=_raw_total(raw, "distance_from_previous_pick_task_cost")
        + _raw_total(raw, "distance_from_last_pick_task_to_path_origin_cost"),
        order_split_count=_raw_total(raw, "order_split_by_trolley_cost"),
    )


def _raw_total(raw: dict[str, dict[str, Any]], name: str) -> int:
    """One constraint's raw cost summed over the trolleys (integral here)."""
    return int(sum(raw[name]["costs"]))


def with_initial_solution(
    problem: OrderPickingRequest, solution: OrderPickingResponse | dict[str, Any]
) -> OrderPickingRequest:
    """A copy of `problem` whose search starts from `solution`: a solved response, or a dict of that shape.

    Trolleys and pick tasks are matched by id. Each trolley's `initial_route` becomes its route in the solution;
    a trolley left out starts empty, and pick tasks in no route are placed by the construction.

    A pick task id is "<order id>-<item position>", so it is only valid for the same items in the same order.
    Raises ValueError for an unknown trolley or pick task and for a task routed twice.
    """
    routes = OrderPickingResponse.model_validate(solution).routes
    if unknown := routes.keys() - {trolley.id for trolley in problem.trolleys}:
        raise ValueError(f"unknown trolley {sorted(unknown)}")
    data = problem.model_dump()
    for trolley in data["trolleys"]:
        trolley["initial_route"] = [stop.pick_task_id for stop in routes.get(trolley["id"], [])]
    return OrderPickingRequest.model_validate(data)


def disruption_reference(request: OrderPickingRequest, reference: OrderPickingResponse | dict[str, Any]):
    """The reference plan of a ``DisruptionCost`` on `request` (a response or its dict) as the engine reads it,
    matched by trolley and pick task id.
    """
    return to_solution(with_initial_solution(request, reference))


def disruption(
    request: OrderPickingRequest,
    solution: OrderPickingResponse | dict[str, Any],
    reference: OrderPickingResponse | dict[str, Any],
) -> DisruptionReport:
    """How far `solution` moved from `reference`, two solutions of `request` matched by trolley and pick task id.

    ``changed``: the pick tasks on another trolley, or now unassigned (what `DisruptionCost` counts).
    ``by_unit``: the same by the trolley id they left. ``reordered``: the pick tasks whose predecessor on their
    route changed. Pick tasks the reference does not route are new and never count.
    """
    plan = to_solution(with_initial_solution(request, solution))
    earlier = disruption_reference(request, reference)
    units = [trolley.id for trolley in request.trolleys]
    return disruption_report(_core.constraint_costs, DisruptionCost, plan, earlier, units)
