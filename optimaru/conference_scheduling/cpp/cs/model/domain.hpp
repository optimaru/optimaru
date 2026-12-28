#ifndef CS_DOMAIN_HPP
#define CS_DOMAIN_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace cs {

// Hard: weighted violation minutes. Soft: weighted preferences and rewards, always integral.
using Score = optimaru::Score;

// A timeslot in minutes from a common origin; midnights are multiples of 1440.
struct Timeslot {
    std::string id;
    std::int64_t startMinute = 0;
    std::int64_t endMinute = 0;
    // Indices into ConferenceSchedule::talkTypes: the talk types the slot accepts.
    std::vector<int> talkTypes;
    std::vector<std::string> tags;

    int durationInMinutes() const { return static_cast<int>(endMinute - startMinute); }
};

struct Room {
    std::string id;
    std::string name;
    int capacity = 0;
    // Indices into ConferenceSchedule::talkTypes: the talk types the room accepts.
    std::vector<int> talkTypes;
    // Timeslot indices.
    std::vector<int> unavailableTimeslots;
    std::vector<std::string> tags;
};

struct Speaker {
    std::string id;
    std::string name;
    // Timeslot indices.
    std::vector<int> unavailableTimeslots;
    std::vector<std::string> requiredTimeslotTags;
    std::vector<std::string> preferredTimeslotTags;
    std::vector<std::string> prohibitedTimeslotTags;
    std::vector<std::string> undesiredTimeslotTags;
    std::vector<std::string> requiredRoomTags;
    std::vector<std::string> preferredRoomTags;
    std::vector<std::string> prohibitedRoomTags;
    std::vector<std::string> undesiredRoomTags;
};

// The entity. slotRoom is the decision: timeslotIndex * roomCount + roomIndex (-1 = unassigned).
// ConferenceSchedule has the helpers that decode it.
struct Talk {
    std::string code;
    std::string title;
    int talkType = 0;           // index into ConferenceSchedule::talkTypes
    std::vector<int> speakers;  // indices into ConferenceSchedule::speakers
    std::vector<std::string> themeTrackTags;
    std::vector<std::string> sectorTags;
    std::vector<std::string> audienceTypes;
    int audienceLevel = 0;
    std::vector<std::string> contentTags;
    std::string language;
    std::vector<std::string> requiredTimeslotTags;
    std::vector<std::string> preferredTimeslotTags;
    std::vector<std::string> prohibitedTimeslotTags;
    std::vector<std::string> undesiredTimeslotTags;
    std::vector<std::string> requiredRoomTags;
    std::vector<std::string> preferredRoomTags;
    std::vector<std::string> prohibitedRoomTags;
    std::vector<std::string> undesiredRoomTags;
    std::vector<std::string> mutuallyExclusiveTalksTags;
    std::vector<int> prerequisiteTalks;  // indices into schedule.talks
    int favoriteCount = 0;
    int crowdControlRisk = 0;

    int slotRoom = -1;  // decision variable; -1 == unassigned

    // A pinned talk is scored but never changes.
    bool pinned = false;
};

// The eight tag sets of a talk or speaker as sorted ids, filled by ScoreCalculator::prepare.
struct PreferenceTagIds {
    std::vector<int> requiredTimeslot;
    std::vector<int> preferredTimeslot;
    std::vector<int> prohibitedTimeslot;
    std::vector<int> undesiredTimeslot;
    std::vector<int> requiredRoom;
    std::vector<int> preferredRoom;
    std::vector<int> prohibitedRoom;
    std::vector<int> undesiredRoom;
};

struct ConferenceSchedule {
    std::string name;
    std::vector<std::string> talkTypes;  // e.g. {"Breakout", "Lab"}
    std::vector<Timeslot> timeslots;
    std::vector<Room> rooms;
    std::vector<Speaker> speakers;
    std::vector<Talk> talks;

    int minimumConsecutiveTalksPauseInMinutes = 30;

    Score score;

    // Set by ScoreCalculator::prepare, which fills the rest once.
    bool prepared = false;

    // Per timeslot.
    std::vector<std::int64_t> slotStart;
    std::vector<std::int64_t> slotEnd;
    std::vector<int> slotDur;
    std::vector<std::int64_t> slotDay;     // calendar day = startMinute / 1440
    std::vector<int> slotDayIndex;         // dense 0..dayCount-1
    std::vector<std::int64_t> daysSorted;  // dense day index -> calendar day
    int dayCount = 0;
    // Whether talk type t may use slot s / room r.
    std::vector<char> typeSlotAllowed;  // t * timeslotCount + s
    std::vector<char> typeRoomAllowed;  // t * roomCount + r
    // 1 = unavailable.
    std::vector<char> roomUnavailableFlat;     // r * timeslotCount + s
    std::vector<char> speakerUnavailableFlat;  // k * timeslotCount + s
    // Sorted tag ids. All tag families share one pool of ids; only sets of one family are compared.
    std::vector<std::vector<int>> slotTagIds;    // per timeslot
    std::vector<std::vector<int>> roomTagIds;    // per room
    std::vector<std::vector<int>> talkThemeIds;  // per talk
    std::vector<std::vector<int>> talkSectorIds;
    std::vector<std::vector<int>> talkAudienceIds;
    std::vector<std::vector<int>> talkContentIds;
    std::vector<std::vector<int>> talkMutexIds;
    std::vector<std::vector<int>> talkPrereqSorted;    // sorted talk indices
    std::vector<std::vector<int>> talkSpeakersSorted;  // sorted speaker ids
    std::vector<int> talkLanguageId;                   // interned language
    std::vector<PreferenceTagIds> talkPrefIds;         // per talk
    std::vector<PreferenceTagIds> speakerPrefIds;      // per speaker

    int timeslotCount() const { return static_cast<int>(timeslots.size()); }
    int roomCount() const { return static_cast<int>(rooms.size()); }
    int talkCount() const { return static_cast<int>(talks.size()); }
    int slotRoomCount() const { return timeslotCount() * roomCount(); }
    int slotRoomOf(int timeslotIndex, int roomIndex) const {
        return timeslotIndex * roomCount() + roomIndex;
    }
    int timeslotIndexOf(int slotRoom) const { return slotRoom / roomCount(); }
    int roomIndexOf(int slotRoom) const { return slotRoom % roomCount(); }
};

}  // namespace cs

// Every talk's value range is the whole (timeslot x room) grid. talkTypeIncompatibilityCost
// penalizes the cells that do not accept the talk's type.
template <>
struct optimaru::SolutionTraits<cs::ConferenceSchedule> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const cs::ConferenceSchedule& s) {
        return static_cast<int>(s.talks.size());
    }
    static int value_count(const cs::ConferenceSchedule& s) { return s.slotRoomCount(); }
    static int value_of(const cs::ConferenceSchedule& s, int talkIndex) {
        return s.talks[talkIndex].slotRoom;
    }
    static void assign(cs::ConferenceSchedule& s, int talkIndex, int slotRoom) {
        s.talks[talkIndex].slotRoom = slotRoom;
    }
    static bool is_pinned(const cs::ConferenceSchedule& s, int talkIndex) {
        return s.talks[talkIndex].pinned;
    }
};

#endif  // CS_DOMAIN_HPP
