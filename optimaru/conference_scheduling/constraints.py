"""Constraint assembly specs — an API for picking the cost function declaratively.

The default path (`cs.solve(schedule)`) enables all thirty-seven constraints at their
default weights. This module is the alternative path next to it:
pick constraints, change weights, change levels, shape the cost, and pass the list to
`solve(schedule, constraints=...)`.

A constraint list reads one way: one class call per constraint::

    import optimaru.conference_scheduling as cs
    from optimaru.conference_scheduling.constraints import (
        ContentConflictCost, RoomConflictCost, get_constraints,
    )

    cs.solve(schedule, constraints=get_constraints())           # the defaults as-is
    cs.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), ContentConflictCost(weight=500),
    ])

Only listed constraints are scored — leave one out and its term disappears from the
score. (The module also carries ready-made default instances: ``room_conflict_cost``
is ``RoomConflictCost()``, and so on.)

Every spec takes five knobs:

- ``weight``   linear multiplier on the constraint cost. ``None`` = the component
               default (``cs.constraint_info()`` reports
               every default level and weight).
- ``level``    ``None`` = the default level, otherwise ``Level.HARD`` or
               ``Level.SOFT`` (or the names ``"hard"`` and ``"soft"``). This use
               case has no medium level: ``level="medium"`` raises ValueError.
- ``exponent`` sign-preserving power shaping: ``weight * sign(c) * |c| ** exponent``.
               Every constraint here is global, so it shapes the one total. 2.0 =
               squared, so concentrated violations grow much costlier.
- ``offset``   (keyword) shifts that shaping of the total; 0.0 = none.
- ``clip``     (keyword) ``True`` (the default) counts only what lies beyond the
               offset, ``sign(c) * max(0, |c| - offset) ** exponent``; ``False``
               shapes ``c - offset`` as it is, so a total below the offset (a 0
               included) lowers the penalty. With an offset it is refused on
               hard (``RoomConflictCost`` by default), because hard 0 must mean
               no violation.

The same constraint may be picked several times; each pick is scored on its own with
its own knobs (its level included) and the picks add up. The content-conflict minutes
plus their square beyond one hour::

    cs.solve(schedule, constraints=[
        RoomConflictCost(),
        ContentConflictCost(),
        ContentConflictCost(weight=1, exponent=2, offset=60),
    ])

``cs.constraint_costs(schedule, picks)`` keys the second pick
``"content_conflict_cost#2"``.

Three terms (`audience_type_diversity_cost`, `audience_level_diversity_cost`,
`language_diversity_cost`) are **rewards**: their raw cost is <= 0, so raising their
weight raises the score. A reward is never hard: ``level="hard"`` raises ValueError (here,
in `score()` and in the C++ core). Everything else is a penalty that flips both ways.

Names (`name`) are the C++ component names in snake_case
(``RoomConflictCost`` -> ``room_conflict_cost``). The core derives them mechanically,
so there is no hand-maintained alias table — check them with `cs.list_constraints()`.
Module-level instance names use the same snake_case, so they match the strings
`list_constraints()` prints.
"""

from .._constraint import Constraint, Level, Score, adopt_spec_classes, score_costs, select
from .._constraint import Disruption as Disruption

# The spec classes, one per file, in definition order: the order of the reference docs.
# isort: off
from ._constraints.talk_type_incompatibility_cost import TalkTypeIncompatibilityCost
from ._constraints.room_unavailability_cost import RoomUnavailabilityCost
from ._constraints.room_conflict_cost import RoomConflictCost
from ._constraints.speaker_unavailability_cost import SpeakerUnavailabilityCost
from ._constraints.speaker_conflict_cost import SpeakerConflictCost
from ._constraints.talk_prerequisite_talks_cost import TalkPrerequisiteTalksCost
from ._constraints.talk_mutually_exclusive_talks_tags_cost import TalkMutuallyExclusiveTalksTagsCost
from ._constraints.consecutive_talks_pause_cost import ConsecutiveTalksPauseCost
from ._constraints.crowd_control_risk_cost import CrowdControlRiskCost
from ._constraints.speaker_required_timeslot_tags_cost import SpeakerRequiredTimeslotTagsCost
from ._constraints.speaker_prohibited_timeslot_tags_cost import SpeakerProhibitedTimeslotTagsCost
from ._constraints.talk_required_timeslot_tags_cost import TalkRequiredTimeslotTagsCost
from ._constraints.talk_prohibited_timeslot_tags_cost import TalkProhibitedTimeslotTagsCost
from ._constraints.speaker_required_room_tags_cost import SpeakerRequiredRoomTagsCost
from ._constraints.speaker_prohibited_room_tags_cost import SpeakerProhibitedRoomTagsCost
from ._constraints.talk_required_room_tags_cost import TalkRequiredRoomTagsCost
from ._constraints.talk_prohibited_room_tags_cost import TalkProhibitedRoomTagsCost
from ._constraints.theme_track_conflict_cost import ThemeTrackConflictCost
from ._constraints.theme_track_room_change_cost import ThemeTrackRoomChangeCost
from ._constraints.sector_conflict_cost import SectorConflictCost
from ._constraints.audience_type_theme_track_conflict_cost import AudienceTypeThemeTrackConflictCost
from ._constraints.content_audience_level_flow_violation_cost import ContentAudienceLevelFlowViolationCost
from ._constraints.content_conflict_cost import ContentConflictCost
from ._constraints.different_day_talks_cost import DifferentDayTalksCost
from ._constraints.popular_talks_room_size_cost import PopularTalksRoomSizeCost
from ._constraints.speaker_preferred_timeslot_tags_cost import SpeakerPreferredTimeslotTagsCost
from ._constraints.speaker_undesired_timeslot_tags_cost import SpeakerUndesiredTimeslotTagsCost
from ._constraints.talk_preferred_timeslot_tags_cost import TalkPreferredTimeslotTagsCost
from ._constraints.talk_undesired_timeslot_tags_cost import TalkUndesiredTimeslotTagsCost
from ._constraints.speaker_preferred_room_tags_cost import SpeakerPreferredRoomTagsCost
from ._constraints.speaker_undesired_room_tags_cost import SpeakerUndesiredRoomTagsCost
from ._constraints.talk_preferred_room_tags_cost import TalkPreferredRoomTagsCost
from ._constraints.talk_undesired_room_tags_cost import TalkUndesiredRoomTagsCost
from ._constraints.speaker_makespan_cost import SpeakerMakespanCost
from ._constraints.audience_type_diversity_cost import AudienceTypeDiversityCost
from ._constraints.audience_level_diversity_cost import AudienceLevelDiversityCost
from ._constraints.language_diversity_cost import LanguageDiversityCost
from ._constraints.disruption_cost import DisruptionCost
# isort: on

adopt_spec_classes(globals())

__all__ = [
    "AudienceLevelDiversityCost",
    "AudienceTypeDiversityCost",
    "AudienceTypeThemeTrackConflictCost",
    "ConsecutiveTalksPauseCost",
    "Constraint",
    "ContentAudienceLevelFlowViolationCost",
    "ContentConflictCost",
    "CrowdControlRiskCost",
    "DifferentDayTalksCost",
    "DisruptionCost",
    "LanguageDiversityCost",
    "Level",
    "PopularTalksRoomSizeCost",
    "RoomConflictCost",
    "RoomUnavailabilityCost",
    "Score",
    "SectorConflictCost",
    "SpeakerConflictCost",
    "SpeakerMakespanCost",
    "SpeakerPreferredRoomTagsCost",
    "SpeakerPreferredTimeslotTagsCost",
    "SpeakerProhibitedRoomTagsCost",
    "SpeakerProhibitedTimeslotTagsCost",
    "SpeakerRequiredRoomTagsCost",
    "SpeakerRequiredTimeslotTagsCost",
    "SpeakerUnavailabilityCost",
    "SpeakerUndesiredRoomTagsCost",
    "SpeakerUndesiredTimeslotTagsCost",
    "TalkMutuallyExclusiveTalksTagsCost",
    "TalkPreferredRoomTagsCost",
    "TalkPreferredTimeslotTagsCost",
    "TalkPrerequisiteTalksCost",
    "TalkProhibitedRoomTagsCost",
    "TalkProhibitedTimeslotTagsCost",
    "TalkRequiredRoomTagsCost",
    "TalkRequiredTimeslotTagsCost",
    "TalkTypeIncompatibilityCost",
    "TalkUndesiredRoomTagsCost",
    "TalkUndesiredTimeslotTagsCost",
    "ThemeTrackConflictCost",
    "ThemeTrackRoomChangeCost",
    "audience_level_diversity_cost",
    "audience_type_diversity_cost",
    "audience_type_theme_track_conflict_cost",
    "consecutive_talks_pause_cost",
    "content_audience_level_flow_violation_cost",
    "content_conflict_cost",
    "crowd_control_risk_cost",
    "different_day_talks_cost",
    "disruption_cost",
    "get_constraints",
    "language_diversity_cost",
    "popular_talks_room_size_cost",
    "room_conflict_cost",
    "room_unavailability_cost",
    "score",
    "sector_conflict_cost",
    "speaker_conflict_cost",
    "speaker_makespan_cost",
    "speaker_preferred_room_tags_cost",
    "speaker_preferred_timeslot_tags_cost",
    "speaker_prohibited_room_tags_cost",
    "speaker_prohibited_timeslot_tags_cost",
    "speaker_required_room_tags_cost",
    "speaker_required_timeslot_tags_cost",
    "speaker_unavailability_cost",
    "speaker_undesired_room_tags_cost",
    "speaker_undesired_timeslot_tags_cost",
    "talk_mutually_exclusive_talks_tags_cost",
    "talk_preferred_room_tags_cost",
    "talk_preferred_timeslot_tags_cost",
    "talk_prerequisite_talks_cost",
    "talk_prohibited_room_tags_cost",
    "talk_prohibited_timeslot_tags_cost",
    "talk_required_room_tags_cost",
    "talk_required_timeslot_tags_cost",
    "talk_type_incompatibility_cost",
    "talk_undesired_room_tags_cost",
    "talk_undesired_timeslot_tags_cost",
    "theme_track_conflict_cost",
    "theme_track_room_change_cost",
]


#: Ready-made default instances (``room_conflict_cost`` is ``RoomConflictCost()``).
talk_type_incompatibility_cost = TalkTypeIncompatibilityCost()
room_unavailability_cost = RoomUnavailabilityCost()
room_conflict_cost = RoomConflictCost()
speaker_unavailability_cost = SpeakerUnavailabilityCost()
speaker_conflict_cost = SpeakerConflictCost()
talk_prerequisite_talks_cost = TalkPrerequisiteTalksCost()
talk_mutually_exclusive_talks_tags_cost = TalkMutuallyExclusiveTalksTagsCost()
consecutive_talks_pause_cost = ConsecutiveTalksPauseCost()
crowd_control_risk_cost = CrowdControlRiskCost()
speaker_required_timeslot_tags_cost = SpeakerRequiredTimeslotTagsCost()
speaker_prohibited_timeslot_tags_cost = SpeakerProhibitedTimeslotTagsCost()
talk_required_timeslot_tags_cost = TalkRequiredTimeslotTagsCost()
talk_prohibited_timeslot_tags_cost = TalkProhibitedTimeslotTagsCost()
speaker_required_room_tags_cost = SpeakerRequiredRoomTagsCost()
speaker_prohibited_room_tags_cost = SpeakerProhibitedRoomTagsCost()
talk_required_room_tags_cost = TalkRequiredRoomTagsCost()
talk_prohibited_room_tags_cost = TalkProhibitedRoomTagsCost()
theme_track_conflict_cost = ThemeTrackConflictCost()
theme_track_room_change_cost = ThemeTrackRoomChangeCost()
sector_conflict_cost = SectorConflictCost()
audience_type_theme_track_conflict_cost = AudienceTypeThemeTrackConflictCost()
content_audience_level_flow_violation_cost = ContentAudienceLevelFlowViolationCost()
content_conflict_cost = ContentConflictCost()
different_day_talks_cost = DifferentDayTalksCost()
popular_talks_room_size_cost = PopularTalksRoomSizeCost()
speaker_preferred_timeslot_tags_cost = SpeakerPreferredTimeslotTagsCost()
speaker_undesired_timeslot_tags_cost = SpeakerUndesiredTimeslotTagsCost()
talk_preferred_timeslot_tags_cost = TalkPreferredTimeslotTagsCost()
talk_undesired_timeslot_tags_cost = TalkUndesiredTimeslotTagsCost()
speaker_preferred_room_tags_cost = SpeakerPreferredRoomTagsCost()
speaker_undesired_room_tags_cost = SpeakerUndesiredRoomTagsCost()
talk_preferred_room_tags_cost = TalkPreferredRoomTagsCost()
talk_undesired_room_tags_cost = TalkUndesiredRoomTagsCost()
speaker_makespan_cost = SpeakerMakespanCost()
audience_type_diversity_cost = AudienceTypeDiversityCost()
audience_level_diversity_cost = AudienceLevelDiversityCost()
language_diversity_cost = LanguageDiversityCost()

#: Not a default: pick it with a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

#: The default set, in list_constraints() order (every constraint is global).
_DEFAULTS = (
    talk_type_incompatibility_cost,
    room_unavailability_cost,
    room_conflict_cost,
    speaker_unavailability_cost,
    speaker_conflict_cost,
    talk_prerequisite_talks_cost,
    talk_mutually_exclusive_talks_tags_cost,
    consecutive_talks_pause_cost,
    crowd_control_risk_cost,
    speaker_required_timeslot_tags_cost,
    speaker_prohibited_timeslot_tags_cost,
    talk_required_timeslot_tags_cost,
    talk_prohibited_timeslot_tags_cost,
    speaker_required_room_tags_cost,
    speaker_prohibited_room_tags_cost,
    talk_required_room_tags_cost,
    talk_prohibited_room_tags_cost,
    theme_track_conflict_cost,
    theme_track_room_change_cost,
    sector_conflict_cost,
    audience_type_theme_track_conflict_cost,
    content_audience_level_flow_violation_cost,
    content_conflict_cost,
    different_day_talks_cost,
    popular_talks_room_size_cost,
    speaker_preferred_timeslot_tags_cost,
    speaker_undesired_timeslot_tags_cost,
    talk_preferred_timeslot_tags_cost,
    talk_undesired_timeslot_tags_cost,
    speaker_preferred_room_tags_cost,
    speaker_undesired_room_tags_cost,
    talk_preferred_room_tags_cost,
    talk_undesired_room_tags_cost,
    speaker_makespan_cost,
    audience_type_diversity_cost,
    audience_level_diversity_cost,
    language_diversity_cost,
)


def get_constraints(constraints: list[Constraint] | None = None) -> list[Constraint]:
    """Return the cost function. Without arguments, all thirty-seven default constraints.

    When `constraints` is given, that list is used as-is — only the listed
    constraints are scored::

        get_constraints([RoomConflictCost(), ContentConflictCost(weight=500)])

    Same contract as the C++ applyConstraints: an empty list (most likely a filter
    that came out empty) raises ValueError; a constraint named several times is
    scored once per pick, each with its own knobs.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Apply specs to raw constraint costs and produce a score — pure Python.

    ``costs`` is what `cs.constraint_costs(schedule)` returns: per constraint, the
    **raw** cost (one global total each; the three rewards are <= 0), before weight,
    exponent, offset and level rounding. Fetch it once and rescore with different
    weights without re-solving::

        raw = cs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), ContentConflictCost(weight=500)])
        score(raw, [ContentConflictCost(), ContentConflictCost(exponent=2, offset=60)])

    No solver and no search are involved. The arithmetic matches the engine —
    each total contributes ``weight * shape(cost, exponent, offset, clip)`` and hard
    contributions are rounded before summing (the same order as the engine). A
    second pick of a constraint reads the same raw cost with its own knobs.

    When ``constraints`` is given, only those constraints are scored — the same
    semantics as `get_constraints`. Unknown names raise ValueError, and so does
    ``level="hard"`` on a reward.
    """
    return score_costs(costs, get_constraints(constraints))
