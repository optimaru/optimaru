"""Constraint specs: choose the cost function of a solve.

Without ``constraints=``, `cs.solve(schedule)` scores every default constraint at its default weight. With a
list, only the listed constraints are scored::

    import optimaru.conference_scheduling as cs
    from optimaru.conference_scheduling.constraints import (
        ContentConflictCost, RoomConflictCost, get_constraints,
    )

    cs.solve(schedule, constraints=get_constraints())           # the defaults
    cs.solve(schedule, constraints=[                             # picked
        RoomConflictCost(), ContentConflictCost(weight=500),
    ])

Every spec takes ``weight``, ``level``, ``exponent``, ``offset`` and ``clip`` (see `optimaru._constraint`);
`cs.constraint_info()` reports the defaults. The levels are hard and soft (no medium), and every constraint has
one total. `AudienceTypeDiversityCost`, `AudienceLevelDiversityCost` and `LanguageDiversityCost` are rewards:
their raw cost is <= 0, a higher weight raises the score, and ``level="hard"`` raises ValueError.

The same constraint may be picked several times, each with its own knobs, and the picks add up. The
content-conflict minutes plus their square beyond one hour::

    cs.solve(schedule, constraints=[
        RoomConflictCost(),
        ContentConflictCost(),
        ContentConflictCost(weight=1, exponent=2, offset=60),
    ])

``cs.constraint_costs(schedule, picks)`` keys the second pick ``"content_conflict_cost#2"``.
"""

from .._constraint import Constraint, Level, adopt_spec_classes, select
from .._constraint import Disruption as Disruption
from .._scoring import Score, score_costs

# In definition order, the order of the reference docs.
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


#: One ready-made default instance each.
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

#: In no default set: it needs a reference plan, ``DisruptionCost(reference=...)``.
disruption_cost = DisruptionCost()

#: The default set, in list_constraints() order.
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
    """The cost function as a list of specs: None = the default set; a list replaces it::

        get_constraints([RoomConflictCost(), ContentConflictCost(weight=500)])

    An empty list raises ValueError. A constraint listed several times is scored once per pick.
    """
    return select(constraints, _DEFAULTS)


def score(costs: dict, constraints: list[Constraint] | None = None) -> Score:
    """Score raw constraint costs in Python, without a solver.

    ``costs`` is what `cs.constraint_costs(schedule)` returns. Fetch it once and rescore it with other weights::

        raw = cs.constraint_costs(schedule)
        score(raw)                     # default set
        score(raw, [RoomConflictCost(), ContentConflictCost(weight=500)])
        score(raw, [ContentConflictCost(), ContentConflictCost(exponent=2, offset=60)])

    The result equals the engine's: each total contributes ``weight * shape(cost, exponent, offset, clip)``,
    hard contributions rounded per constraint. Only the listed constraints are scored (None = the defaults).
    Unknown names raise ValueError.
    """
    return score_costs(costs, get_constraints(constraints))
