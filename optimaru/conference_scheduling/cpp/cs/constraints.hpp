#ifndef CS_CONSTRAINTS_HPP
#define CS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "cs/score/constraint/audience_level_diversity_cost.hpp"
#include "cs/score/constraint/audience_type_diversity_cost.hpp"
#include "cs/score/constraint/audience_type_theme_track_conflict_cost.hpp"
#include "cs/score/constraint/common.hpp"
#include "cs/score/constraint/consecutive_talks_pause_cost.hpp"
#include "cs/score/constraint/content_audience_level_flow_violation_cost.hpp"
#include "cs/score/constraint/content_conflict_cost.hpp"
#include "cs/score/constraint/crowd_control_risk_cost.hpp"
#include "cs/score/constraint/different_day_talks_cost.hpp"
#include "cs/score/constraint/language_diversity_cost.hpp"
#include "cs/score/constraint/popular_talks_room_size_cost.hpp"
#include "cs/score/constraint/room_conflict_cost.hpp"
#include "cs/score/constraint/room_unavailability_cost.hpp"
#include "cs/score/constraint/sector_conflict_cost.hpp"
#include "cs/score/constraint/speaker_conflict_cost.hpp"
#include "cs/score/constraint/speaker_makespan_cost.hpp"
#include "cs/score/constraint/speaker_preferred_room_tags_cost.hpp"
#include "cs/score/constraint/speaker_preferred_timeslot_tags_cost.hpp"
#include "cs/score/constraint/speaker_prohibited_room_tags_cost.hpp"
#include "cs/score/constraint/speaker_prohibited_timeslot_tags_cost.hpp"
#include "cs/score/constraint/speaker_required_room_tags_cost.hpp"
#include "cs/score/constraint/speaker_required_timeslot_tags_cost.hpp"
#include "cs/score/constraint/speaker_unavailability_cost.hpp"
#include "cs/score/constraint/speaker_undesired_room_tags_cost.hpp"
#include "cs/score/constraint/speaker_undesired_timeslot_tags_cost.hpp"
#include "cs/score/constraint/talk_mutually_exclusive_talks_tags_cost.hpp"
#include "cs/score/constraint/talk_preferred_room_tags_cost.hpp"
#include "cs/score/constraint/talk_preferred_timeslot_tags_cost.hpp"
#include "cs/score/constraint/talk_prerequisite_talks_cost.hpp"
#include "cs/score/constraint/talk_prohibited_room_tags_cost.hpp"
#include "cs/score/constraint/talk_prohibited_timeslot_tags_cost.hpp"
#include "cs/score/constraint/talk_required_room_tags_cost.hpp"
#include "cs/score/constraint/talk_required_timeslot_tags_cost.hpp"
#include "cs/score/constraint/talk_type_incompatibility_cost.hpp"
#include "cs/score/constraint/talk_undesired_room_tags_cost.hpp"
#include "cs/score/constraint/talk_undesired_timeslot_tags_cost.hpp"
#include "cs/score/constraint/theme_track_conflict_cost.hpp"
#include "cs/score/constraint/theme_track_room_change_cost.hpp"

namespace cs {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("audienceLevelDiversityCost", 2)
//         .soft("roomConflictCost")
//         .drop("audienceTypeDiversityCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<TalkTypeIncompatibilityCost>();
    assembly.emplace<RoomUnavailabilityCost>();
    assembly.emplace<RoomConflictCost>();
    assembly.emplace<SpeakerUnavailabilityCost>();
    assembly.emplace<SpeakerConflictCost>();
    assembly.emplace<TalkPrerequisiteTalksCost>();
    assembly.emplace<TalkMutuallyExclusiveTalksTagsCost>();
    assembly.emplace<ConsecutiveTalksPauseCost>();
    assembly.emplace<CrowdControlRiskCost>();
    assembly.emplace<SpeakerRequiredTimeslotTagsCost>();
    assembly.emplace<SpeakerProhibitedTimeslotTagsCost>();
    assembly.emplace<TalkRequiredTimeslotTagsCost>();
    assembly.emplace<TalkProhibitedTimeslotTagsCost>();
    assembly.emplace<SpeakerRequiredRoomTagsCost>();
    assembly.emplace<SpeakerProhibitedRoomTagsCost>();
    assembly.emplace<TalkRequiredRoomTagsCost>();
    assembly.emplace<TalkProhibitedRoomTagsCost>();
    assembly.emplace<ThemeTrackConflictCost>();
    assembly.emplace<ThemeTrackRoomChangeCost>();
    assembly.emplace<SectorConflictCost>();
    assembly.emplace<AudienceTypeThemeTrackConflictCost>();
    assembly.emplace<ContentAudienceLevelFlowViolationCost>();
    assembly.emplace<ContentConflictCost>();
    assembly.emplace<DifferentDayTalksCost>();
    assembly.emplace<PopularTalksRoomSizeCost>();
    assembly.emplace<SpeakerPreferredTimeslotTagsCost>();
    assembly.emplace<SpeakerUndesiredTimeslotTagsCost>();
    assembly.emplace<TalkPreferredTimeslotTagsCost>();
    assembly.emplace<TalkUndesiredTimeslotTagsCost>();
    assembly.emplace<SpeakerPreferredRoomTagsCost>();
    assembly.emplace<SpeakerUndesiredRoomTagsCost>();
    assembly.emplace<TalkPreferredRoomTagsCost>();
    assembly.emplace<TalkUndesiredRoomTagsCost>();
    assembly.emplace<SpeakerMakespanCost>();
    assembly.emplace<AudienceTypeDiversityCost>();
    assembly.emplace<AudienceLevelDiversityCost>();
    assembly.emplace<LanguageDiversityCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace cs

#endif  // CS_CONSTRAINTS_HPP
