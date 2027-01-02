"""Every constraint of `optimaru.conference_scheduling`, one per file of `_constraints/`.

Written by scripts/catalog.py: do not edit.
"""

from .._constraint import default_set
from ._constraints.audience_level_diversity_cost import AudienceLevelDiversityCost
from ._constraints.audience_type_diversity_cost import AudienceTypeDiversityCost
from ._constraints.audience_type_theme_track_conflict_cost import AudienceTypeThemeTrackConflictCost
from ._constraints.consecutive_talks_pause_cost import ConsecutiveTalksPauseCost
from ._constraints.content_audience_level_flow_violation_cost import ContentAudienceLevelFlowViolationCost
from ._constraints.content_conflict_cost import ContentConflictCost
from ._constraints.crowd_control_risk_cost import CrowdControlRiskCost
from ._constraints.different_day_talks_cost import DifferentDayTalksCost
from ._constraints.disruption_cost import DisruptionCost
from ._constraints.language_diversity_cost import LanguageDiversityCost
from ._constraints.popular_talks_room_size_cost import PopularTalksRoomSizeCost
from ._constraints.room_conflict_cost import RoomConflictCost
from ._constraints.room_unavailability_cost import RoomUnavailabilityCost
from ._constraints.sector_conflict_cost import SectorConflictCost
from ._constraints.speaker_conflict_cost import SpeakerConflictCost
from ._constraints.speaker_makespan_cost import SpeakerMakespanCost
from ._constraints.speaker_preferred_room_tags_cost import SpeakerPreferredRoomTagsCost
from ._constraints.speaker_preferred_timeslot_tags_cost import SpeakerPreferredTimeslotTagsCost
from ._constraints.speaker_prohibited_room_tags_cost import SpeakerProhibitedRoomTagsCost
from ._constraints.speaker_prohibited_timeslot_tags_cost import SpeakerProhibitedTimeslotTagsCost
from ._constraints.speaker_required_room_tags_cost import SpeakerRequiredRoomTagsCost
from ._constraints.speaker_required_timeslot_tags_cost import SpeakerRequiredTimeslotTagsCost
from ._constraints.speaker_unavailability_cost import SpeakerUnavailabilityCost
from ._constraints.speaker_undesired_room_tags_cost import SpeakerUndesiredRoomTagsCost
from ._constraints.speaker_undesired_timeslot_tags_cost import SpeakerUndesiredTimeslotTagsCost
from ._constraints.talk_mutually_exclusive_talks_tags_cost import TalkMutuallyExclusiveTalksTagsCost
from ._constraints.talk_preferred_room_tags_cost import TalkPreferredRoomTagsCost
from ._constraints.talk_preferred_timeslot_tags_cost import TalkPreferredTimeslotTagsCost
from ._constraints.talk_prerequisite_talks_cost import TalkPrerequisiteTalksCost
from ._constraints.talk_prohibited_room_tags_cost import TalkProhibitedRoomTagsCost
from ._constraints.talk_prohibited_timeslot_tags_cost import TalkProhibitedTimeslotTagsCost
from ._constraints.talk_required_room_tags_cost import TalkRequiredRoomTagsCost
from ._constraints.talk_required_timeslot_tags_cost import TalkRequiredTimeslotTagsCost
from ._constraints.talk_type_incompatibility_cost import TalkTypeIncompatibilityCost
from ._constraints.talk_undesired_room_tags_cost import TalkUndesiredRoomTagsCost
from ._constraints.talk_undesired_timeslot_tags_cost import TalkUndesiredTimeslotTagsCost
from ._constraints.theme_track_conflict_cost import ThemeTrackConflictCost
from ._constraints.theme_track_room_change_cost import ThemeTrackRoomChangeCost

__all__ = [
    "AudienceLevelDiversityCost",
    "AudienceTypeDiversityCost",
    "AudienceTypeThemeTrackConflictCost",
    "ConsecutiveTalksPauseCost",
    "ContentAudienceLevelFlowViolationCost",
    "ContentConflictCost",
    "CrowdControlRiskCost",
    "DifferentDayTalksCost",
    "DisruptionCost",
    "LanguageDiversityCost",
    "PopularTalksRoomSizeCost",
    "RoomConflictCost",
    "RoomUnavailabilityCost",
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
    "language_diversity_cost",
    "popular_talks_room_size_cost",
    "room_conflict_cost",
    "room_unavailability_cost",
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

audience_level_diversity_cost = AudienceLevelDiversityCost()
audience_type_diversity_cost = AudienceTypeDiversityCost()
audience_type_theme_track_conflict_cost = AudienceTypeThemeTrackConflictCost()
consecutive_talks_pause_cost = ConsecutiveTalksPauseCost()
content_audience_level_flow_violation_cost = ContentAudienceLevelFlowViolationCost()
content_conflict_cost = ContentConflictCost()
crowd_control_risk_cost = CrowdControlRiskCost()
different_day_talks_cost = DifferentDayTalksCost()
disruption_cost = DisruptionCost()
language_diversity_cost = LanguageDiversityCost()
popular_talks_room_size_cost = PopularTalksRoomSizeCost()
room_conflict_cost = RoomConflictCost()
room_unavailability_cost = RoomUnavailabilityCost()
sector_conflict_cost = SectorConflictCost()
speaker_conflict_cost = SpeakerConflictCost()
speaker_makespan_cost = SpeakerMakespanCost()
speaker_preferred_room_tags_cost = SpeakerPreferredRoomTagsCost()
speaker_preferred_timeslot_tags_cost = SpeakerPreferredTimeslotTagsCost()
speaker_prohibited_room_tags_cost = SpeakerProhibitedRoomTagsCost()
speaker_prohibited_timeslot_tags_cost = SpeakerProhibitedTimeslotTagsCost()
speaker_required_room_tags_cost = SpeakerRequiredRoomTagsCost()
speaker_required_timeslot_tags_cost = SpeakerRequiredTimeslotTagsCost()
speaker_unavailability_cost = SpeakerUnavailabilityCost()
speaker_undesired_room_tags_cost = SpeakerUndesiredRoomTagsCost()
speaker_undesired_timeslot_tags_cost = SpeakerUndesiredTimeslotTagsCost()
talk_mutually_exclusive_talks_tags_cost = TalkMutuallyExclusiveTalksTagsCost()
talk_preferred_room_tags_cost = TalkPreferredRoomTagsCost()
talk_preferred_timeslot_tags_cost = TalkPreferredTimeslotTagsCost()
talk_prerequisite_talks_cost = TalkPrerequisiteTalksCost()
talk_prohibited_room_tags_cost = TalkProhibitedRoomTagsCost()
talk_prohibited_timeslot_tags_cost = TalkProhibitedTimeslotTagsCost()
talk_required_room_tags_cost = TalkRequiredRoomTagsCost()
talk_required_timeslot_tags_cost = TalkRequiredTimeslotTagsCost()
talk_type_incompatibility_cost = TalkTypeIncompatibilityCost()
talk_undesired_room_tags_cost = TalkUndesiredRoomTagsCost()
talk_undesired_timeslot_tags_cost = TalkUndesiredTimeslotTagsCost()
theme_track_conflict_cost = ThemeTrackConflictCost()
theme_track_room_change_cost = ThemeTrackRoomChangeCost()

#: What a solve scores unless told otherwise, in the order of the file names.
DEFAULTS = default_set(globals())
