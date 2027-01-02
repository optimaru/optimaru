#include "cs/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "cs/constraints.hpp"
#include "optimaru/utils/unique_ids.hpp"

namespace cs {

namespace {

// The distinct strings as sorted ids.
std::vector<int> internSorted(std::unordered_map<std::string, int>& pool,
                              const std::vector<std::string>& values) {
    std::vector<int> ids;
    ids.reserve(values.size());
    for (const std::string& value : values) {
        auto it = pool.find(value);
        if (it == pool.end()) it = pool.emplace(value, static_cast<int>(pool.size())).first;
        ids.push_back(it->second);
    }
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

}  // namespace

int ScoreCalculator::overlappingCount(const std::vector<int>& left, const std::vector<int>& right) {
    int count = 0;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < left.size() && j < right.size()) {
        if (left[i] < right[j])
            ++i;
        else if (right[j] < left[i])
            ++j;
        else {
            ++count;
            ++i;
            ++j;
        }
    }
    return count;
}

int ScoreCalculator::missingCount(const std::vector<int>& required,
                                  const std::vector<int>& available) {
    return static_cast<int>(required.size()) - overlappingCount(required, available);
}

void ScoreCalculator::prepare(ConferenceSchedule& schedule) {
    if (schedule.prepared) return;

    optimaru::require_unique_ids(schedule.timeslots, "timeslot");
    optimaru::require_unique_ids(schedule.rooms, "room");
    optimaru::require_unique_ids(schedule.speakers, "speaker");
    optimaru::require_unique_keys(schedule.talks, &Talk::code, "talk", "code");

    const int slotCount = schedule.timeslotCount();
    const int roomCount = schedule.roomCount();
    const int typeCount = static_cast<int>(schedule.talkTypes.size());
    const int speakerCount = static_cast<int>(schedule.speakers.size());
    const int talkCount = schedule.talkCount();

    // What the scoring indexes without a range check. The positions listed on timeslots, rooms and
    // speakers and in prerequisiteTalks are skipped when out of range. A timeslot that ends before
    // it starts would turn penalties into rewards.
    for (const Timeslot& slot : schedule.timeslots) {
        if (slot.endMinute < slot.startMinute)
            throw std::invalid_argument("timeslot " + slot.id + ": end is before start");
    }
    for (const Talk& talk : schedule.talks) {
        if (talk.talkType < 0 || talk.talkType >= typeCount)
            throw std::invalid_argument("talk " + talk.code + ": talk type index out of range");
        for (int speaker : talk.speakers) {
            if (speaker < 0 || speaker >= speakerCount)
                throw std::invalid_argument("talk " + talk.code + ": speaker index out of range");
        }
        if (talk.slotRoom < -1 || talk.slotRoom >= schedule.slotRoomCount())
            throw std::invalid_argument("talk " + talk.code + ": slotRoom out of range");
    }

    schedule.slotStart.assign(slotCount, 0);
    schedule.slotEnd.assign(slotCount, 0);
    schedule.slotDur.assign(slotCount, 0);
    schedule.slotDay.assign(slotCount, 0);
    schedule.daysSorted.clear();
    for (int s = 0; s < slotCount; ++s) {
        const Timeslot& slot = schedule.timeslots[s];
        schedule.slotStart[s] = slot.startMinute;
        schedule.slotEnd[s] = slot.endMinute;
        schedule.slotDur[s] = slot.durationInMinutes();
        schedule.slotDay[s] = slot.startMinute / 1440;
        schedule.daysSorted.push_back(schedule.slotDay[s]);
    }
    std::sort(schedule.daysSorted.begin(), schedule.daysSorted.end());
    schedule.daysSorted.erase(std::unique(schedule.daysSorted.begin(), schedule.daysSorted.end()),
                              schedule.daysSorted.end());
    schedule.dayCount = static_cast<int>(schedule.daysSorted.size());
    schedule.slotDayIndex.assign(slotCount, 0);
    for (int s = 0; s < slotCount; ++s) {
        schedule.slotDayIndex[s] =
                static_cast<int>(std::lower_bound(schedule.daysSorted.begin(),
                                                  schedule.daysSorted.end(), schedule.slotDay[s]) -
                                 schedule.daysSorted.begin());
    }

    schedule.typeSlotAllowed.assign(static_cast<std::size_t>(typeCount) * slotCount, 0);
    for (int s = 0; s < slotCount; ++s) {
        for (int t : schedule.timeslots[s].talkTypes) {
            if (t >= 0 && t < typeCount)
                schedule.typeSlotAllowed[static_cast<std::size_t>(t) * slotCount + s] = 1;
        }
    }
    schedule.typeRoomAllowed.assign(static_cast<std::size_t>(typeCount) * roomCount, 0);
    for (int r = 0; r < roomCount; ++r) {
        for (int t : schedule.rooms[r].talkTypes) {
            if (t >= 0 && t < typeCount)
                schedule.typeRoomAllowed[static_cast<std::size_t>(t) * roomCount + r] = 1;
        }
    }

    schedule.roomUnavailableFlat.assign(static_cast<std::size_t>(roomCount) * slotCount, 0);
    for (int r = 0; r < roomCount; ++r) {
        for (int s : schedule.rooms[r].unavailableTimeslots) {
            if (s >= 0 && s < slotCount)
                schedule.roomUnavailableFlat[static_cast<std::size_t>(r) * slotCount + s] = 1;
        }
    }
    schedule.speakerUnavailableFlat.assign(static_cast<std::size_t>(speakerCount) * slotCount, 0);
    for (int k = 0; k < speakerCount; ++k) {
        for (int s : schedule.speakers[k].unavailableTimeslots) {
            if (s >= 0 && s < slotCount)
                schedule.speakerUnavailableFlat[static_cast<std::size_t>(k) * slotCount + s] = 1;
        }
    }

    std::unordered_map<std::string, int> pool;
    schedule.slotTagIds.resize(slotCount);
    for (int s = 0; s < slotCount; ++s)
        schedule.slotTagIds[s] = internSorted(pool, schedule.timeslots[s].tags);
    schedule.roomTagIds.resize(roomCount);
    for (int r = 0; r < roomCount; ++r)
        schedule.roomTagIds[r] = internSorted(pool, schedule.rooms[r].tags);

    schedule.talkThemeIds.resize(talkCount);
    schedule.talkSectorIds.resize(talkCount);
    schedule.talkAudienceIds.resize(talkCount);
    schedule.talkContentIds.resize(talkCount);
    schedule.talkMutexIds.resize(talkCount);
    schedule.talkPrereqSorted.resize(talkCount);
    schedule.talkSpeakersSorted.resize(talkCount);
    schedule.talkLanguageId.assign(talkCount, -1);
    schedule.talkPrefIds.resize(talkCount);
    auto sortedUnique = [](std::vector<int> v) {
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
        return v;
    };
    for (int i = 0; i < talkCount; ++i) {
        const Talk& talk = schedule.talks[i];
        schedule.talkThemeIds[i] = internSorted(pool, talk.themeTrackTags);
        schedule.talkSectorIds[i] = internSorted(pool, talk.sectorTags);
        schedule.talkAudienceIds[i] = internSorted(pool, talk.audienceTypes);
        schedule.talkContentIds[i] = internSorted(pool, talk.contentTags);
        schedule.talkMutexIds[i] = internSorted(pool, talk.mutuallyExclusiveTalksTags);
        schedule.talkPrereqSorted[i] = sortedUnique(talk.prerequisiteTalks);
        schedule.talkSpeakersSorted[i] = sortedUnique(talk.speakers);
        schedule.talkLanguageId[i] = internSorted(pool, {talk.language}).front();
        PreferenceTagIds& p = schedule.talkPrefIds[i];
        p.requiredTimeslot = internSorted(pool, talk.requiredTimeslotTags);
        p.preferredTimeslot = internSorted(pool, talk.preferredTimeslotTags);
        p.prohibitedTimeslot = internSorted(pool, talk.prohibitedTimeslotTags);
        p.undesiredTimeslot = internSorted(pool, talk.undesiredTimeslotTags);
        p.requiredRoom = internSorted(pool, talk.requiredRoomTags);
        p.preferredRoom = internSorted(pool, talk.preferredRoomTags);
        p.prohibitedRoom = internSorted(pool, talk.prohibitedRoomTags);
        p.undesiredRoom = internSorted(pool, talk.undesiredRoomTags);
    }
    schedule.speakerPrefIds.resize(speakerCount);
    for (int k = 0; k < speakerCount; ++k) {
        const Speaker& speaker = schedule.speakers[k];
        PreferenceTagIds& p = schedule.speakerPrefIds[k];
        p.requiredTimeslot = internSorted(pool, speaker.requiredTimeslotTags);
        p.preferredTimeslot = internSorted(pool, speaker.preferredTimeslotTags);
        p.prohibitedTimeslot = internSorted(pool, speaker.prohibitedTimeslotTags);
        p.undesiredTimeslot = internSorted(pool, speaker.undesiredTimeslotTags);
        p.requiredRoom = internSorted(pool, speaker.requiredRoomTags);
        p.preferredRoom = internSorted(pool, speaker.preferredRoomTags);
        p.prohibitedRoom = internSorted(pool, speaker.prohibitedRoomTags);
        p.undesiredRoom = internSorted(pool, speaker.undesiredRoomTags);
    }

    schedule.prepared = true;
}

Score ScoreCalculator::score(ConferenceSchedule& schedule) {
    prepare(schedule);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
    return schedule.score;
}

}  // namespace cs
