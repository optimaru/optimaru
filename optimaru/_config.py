# SPDX-License-Identifier: Apache-2.0
"""How a `SolverConfig` is laid out: its settings in groups, one per stage of a solve::

    construction   the first solution
    stop           when the search stops
    cost           what a solution is scored on (beyond the `constraints=` of solve)
    perturbation   when the search counts as stalled, and the ruin & recreate kick it takes
    strategies     a step's move: each built-in strategy, by its share
    custom_moves   a step's move: the use case's own moves and those of move libraries (`optimaru.moves`)
    moves          a step's move: each small move, by its weight on the steps left
    selection      what a small move moves: nearby candidates and the use case's hints
    acceptance     whether the candidate becomes the current solution
    ruin_recreate  the ruin operators, their selection and the repair, shared by the
                   kick and the strategies that ruin
    run            seeds, parallel starts and debugging aids

A setting is ``config.<group>.<name>``, or given per group when the config is made::

    config = vehicle_routing.SolverConfig(stop={"time_limit_seconds": 10})
    config.moves.two_opt_weight = 0.2

The compiled ``SolverConfig`` binds each setting under that path, ``"stop.time_limit_seconds"``
(``core/optimaru/python/config_binding.hpp`` and the ``bindings.cpp`` of a use case), and `grouped` makes the groups
from it. A group shows its settings in the order they are bound.
"""

from __future__ import annotations

from typing import Any

from ._solve import stamp_start

__all__ = ["GROUPS", "LOCAL_SETTINGS", "grouped", "set_nested"]

#: The groups, in the order a solve meets them (also the order of `repr` and `to_dict`).
GROUPS: tuple[str, ...] = (
    "construction",
    "stop",
    "cost",
    "perturbation",
    "strategies",
    "custom_moves",
    "moves",
    "selection",
    "acceptance",
    "ruin_recreate",
    "run",
)

#: Settings that only make sense in this process: a callback, and loaded code with its share. `to_dict` leaves
#: them out and `set_nested` refuses them.
LOCAL_SETTINGS = frozenset({"run.on_new_best", "custom_moves.libraries", "custom_moves.library_share"})


class _Group:
    """One group of a config: ``config.perturbation``. Reads and writes go to the config itself."""

    __slots__ = ("_config", "_group", "_settings")

    def __init__(self, config: Any, group: str, settings: dict[str, property]) -> None:
        object.__setattr__(self, "_config", config)
        object.__setattr__(self, "_group", group)
        object.__setattr__(self, "_settings", settings)  # by name in the group

    def _setting(self, name: str) -> Any:
        try:
            return self._settings[name]
        except KeyError:
            options = ", ".join(self._settings) or "none"
            raise AttributeError(f"SolverConfig.{self._group} has no setting {name!r} (it has: {options})") from None

    def __getattr__(self, name: str) -> Any:
        if name.startswith("__"):
            raise AttributeError(name)
        return self._setting(name).__get__(self._config)

    def __setattr__(self, name: str, value: Any) -> None:
        self._setting(name).__set__(self._config, value)

    def __dir__(self) -> list[str]:
        return list(self._settings)

    def to_dict(self) -> dict[str, Any]:
        """This group's settings by name (`LOCAL_SETTINGS` left out)."""
        return {name: value for name, value in self._values().items() if f"{self._group}.{name}" not in LOCAL_SETTINGS}

    def _values(self) -> dict[str, Any]:
        """Every setting by name but the callback, which is another object each time it is read."""
        return {name: getattr(self, name) for name in self._settings if name != "on_new_best"}

    def __repr__(self) -> str:
        body = ", ".join(f"{k}={v!r}" for k, v in self._values().items())
        return f"{self._group}({body})"

    def __eq__(self, other: object) -> bool:
        return isinstance(other, _Group) and self._group == other._group and self._values() == other._values()

    __hash__ = None  # type: ignore[assignment]


class _GroupAccess:
    """The class attribute behind ``config.<group>``."""

    def __init__(self, group: str, settings: dict[str, property]) -> None:
        self.group = group
        self.settings = settings
        self.__doc__ = f"{group}: " + ", ".join(settings)

    def __get__(self, config: Any, owner: type | None = None) -> Any:
        if config is None:
            return self
        return _Group(config, self.group, self.settings)

    def __set__(self, config: Any, values: Any) -> None:
        if isinstance(values, _Group):  # another config's
            values = values._values()
        if not isinstance(values, dict):
            raise TypeError(f"SolverConfig.{self.group} takes a dict of its settings, not {type(values).__name__}")
        view = _Group(config, self.group, self.settings)
        for name, value in values.items():
            setattr(view, name, value)


def grouped(compiled: type, *, module: str | None = None) -> type:
    """Lay out a package's compiled ``SolverConfig`` by group, in place, and return it.

    The class itself changes, so every config is grouped, wherever it is made.
    """
    if "GROUPS" in compiled.__dict__:
        return compiled
    layout: dict[str, dict[str, property]] = {group: {} for group in GROUPS}
    for path, setting in list(vars(compiled).items()):
        if not isinstance(setting, property):
            continue
        group, _, name = path.partition(".")
        if group not in GROUPS or not name:
            raise RuntimeError(f"{compiled.__module__}.{compiled.__name__}: {path} is not <group>.<name>")
        layout[group][name] = _libraries_of(setting) if path == "custom_moves.libraries" else setting
        delattr(compiled, path)
    groups = tuple(group for group in GROUPS if layout[group])
    compiled_init = compiled.__init__

    def _unknown(attr: str) -> str:
        return f"SolverConfig has no group {attr!r} (it has: {', '.join(groups)})"

    def __init__(self, **values: Any) -> None:
        compiled_init(self)
        stamp_start(self)  # made during a solve() / solve_request() call, its time limit counts from the call
        for group, settings in values.items():
            if group not in groups:
                raise TypeError(_unknown(group))
            setattr(self, group, settings)

    def __getattr__(self, attr: str) -> Any:  # only reached for a name the class does not have
        if attr.startswith("__"):
            raise AttributeError(attr)
        raise AttributeError(_unknown(attr))

    def __setattr__(self, attr: str, value: Any) -> None:
        if attr not in groups:
            raise AttributeError(_unknown(attr))
        object.__setattr__(self, attr, value)  # through _GroupAccess.__set__

    def to_dict(self) -> dict[str, dict[str, Any]]:
        """The settings by group and name, the shape of a request's ``solver_parameters``, without
        `LOCAL_SETTINGS`.
        """
        return {g: settings for g in groups if (settings := getattr(self, g).to_dict())}

    def __repr__(self) -> str:
        return "SolverConfig(" + ", ".join(repr(getattr(self, g)) for g in groups) + ")"

    def __eq__(self, other: object) -> bool:
        return type(other) is type(self) and all(getattr(self, g) == getattr(other, g) for g in groups)

    members: dict[str, Any] = {
        "GROUPS": groups,
        "__init__": __init__,
        "__getattr__": __getattr__,
        "__setattr__": __setattr__,
        "__repr__": __repr__,
        "__eq__": __eq__,
        "__hash__": None,
        "to_dict": to_dict,
    }
    for group in groups:
        members[group] = _GroupAccess(group, layout[group])
    for key, value in members.items():
        setattr(compiled, key, value)
    if module:
        compiled.__module__ = module
    compiled.__doc__ = (
        (compiled.__doc__ or "")
        + "\n\nSettings by stage of the solve: "
        + ", ".join(f"``{g}``" for g in groups)
        + ". See `optimaru._config`."
    )
    return compiled


def _libraries_of(compiled: Any) -> property:
    """``custom_moves.libraries`` over the compiled field, which holds the addresses of the libraries."""

    def read(config: Any) -> Any:
        from .moves import _libraries

        return _libraries(compiled.__get__(config))

    def write(config: Any, libraries: Any) -> None:
        from .moves import _addresses

        compiled.__set__(config, _addresses(libraries))

    return property(read, write)


def set_nested(config: Any, parameters: dict[str, Any], *, refused: frozenset[str] = frozenset()) -> None:
    """Apply ``{"group": {"name": value}}`` to a config (a request's ``solver_parameters``).

    Raises ValueError for an unknown group or name, a ``group.name`` in ``refused`` (settings the caller
    controls elsewhere) and one in `LOCAL_SETTINGS`. ``None`` leaves a setting as it is, a list becomes the
    ``stop.target_score`` tuple, and the name of an enum member becomes the member.
    """
    groups = getattr(type(config), "GROUPS", ())
    for group, settings in parameters.items():
        if group not in groups:
            raise ValueError(f"unknown solver parameter group: {group} (the groups are: {', '.join(groups)})")
        if not isinstance(settings, dict):
            raise ValueError(f"solver parameter group {group!r} takes an object of settings")
        view = getattr(config, group)
        for name, value in settings.items():
            if f"{group}.{name}" in refused:
                raise ValueError(f"solver parameter {group}.{name} is controlled by the solve request")
            if f"{group}.{name}" in LOCAL_SETTINGS or name not in dir(view):
                raise ValueError(f"unknown solver parameter: {group}.{name}")
            if value is None:
                continue
            current = getattr(view, name)
            if name == "target_score" and isinstance(value, list):
                value = tuple(value)
            elif isinstance(value, str) and hasattr(type(current), value):
                value = getattr(type(current), value)
            try:
                setattr(view, name, value)
            except (TypeError, ValueError) as exc:
                raise ValueError(f"invalid solver parameter {group}.{name}: {exc}") from exc
