// Unit tests of the conference-scheduling solver.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/score/constraint/common.hpp"
#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/score/calculation/tallies.hpp"
#include "cs/solver.hpp"
#include "optimaru/solution/editor.hpp"
#include "optimaru/testing/check.hpp"

using namespace cs;

namespace {

using optimaru::testing::check;
using optimaru::testing::failures;

void checkUnits(const std::string& label, std::int64_t actual, std::int64_t expected) {
    const bool ok = actual == expected;
    std::printf("  [%s] %-46s got=%lld expected=%lld\n", ok ? "PASS" : "FAIL", label.c_str(),
                static_cast<long long>(actual), static_cast<long long>(expected));
    if (!ok) ++failures;
}

void checkScore(const std::string& label, const Score& actual, long long expectedHard,
                double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-46s got=%s expected=%lldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// One talk type, six timeslots and three rooms, no tags and no unavailability:
//   s0 540-600 (day 0)          s1 540-600 (day 0, the same time)
//   s2 570-630 (overlaps s0/s1 by 30)
//   s3 630-690 (touches s2)
//   s4 1980-2040 (day 1)        s5 3420-3480 (day 2)
ConferenceSchedule makeBase() {
    ConferenceSchedule c;
    c.name = "test";
    c.talkTypes = {"B"};
    auto slot = [](const char* id, std::int64_t start, std::int64_t end) {
        Timeslot t;
        t.id = id;
        t.startMinute = start;
        t.endMinute = end;
        t.talkTypes = {0};
        return t;
    };
    c.timeslots = {slot("s0", 540, 600), slot("s1", 540, 600),   slot("s2", 570, 630),
                   slot("s3", 630, 690), slot("s4", 1980, 2040), slot("s5", 3420, 3480)};
    auto room = [](const char* id, int capacity) {
        Room r;
        r.id = id;
        r.capacity = capacity;
        r.talkTypes = {0};
        return r;
    };
    c.rooms = {room("r0", 100), room("r1", 200), room("r2", 300)};
    for (int k = 0; k < 4; ++k) {
        Speaker s;
        s.id = "k" + std::to_string(k);
        s.name = s.id;
        c.speakers.push_back(std::move(s));
    }
    return c;
}

// Slot -1 leaves the talk unassigned.
int addTalk(ConferenceSchedule& c, const std::string& code, std::vector<int> speakers,
            int slot = -1, int room = 0) {
    Talk t;
    t.code = code;
    t.talkType = 0;
    t.speakers = std::move(speakers);
    t.language = "en";
    t.slotRoom = slot < 0 ? -1 : c.slotRoomOf(slot, room);
    c.talks.push_back(std::move(t));
    return static_cast<int>(c.talks.size()) - 1;
}

// Each constraint against hand-calculated units.
void verifyConstraints() {
    std::printf("== (a) Verifying each constraint in isolation ==\n");

    // An "L" talk in a "B"-only slot and room: 2 x 60.
    {
        ConferenceSchedule c = makeBase();
        c.talkTypes.push_back("L");
        int i = addTalk(c, "A", {0}, 0, 0);
        c.talks[i].talkType = 1;
        Breakdown b = ScoreCalculator::computeBreakdown(c);
        checkUnits("talkTypeIncompatibilityCost both", b.talkTypeIncompatibilityCost, 120);
        checkScore("talkTypeIncompatibilityCost score", b.toScore(), -12000000, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        c.talkTypes.push_back("L");
        c.rooms[0].talkTypes = {0, 1};  // room now admits "L"
        int i = addTalk(c, "A", {0}, 0, 0);
        c.talks[i].talkType = 1;
        checkUnits("talkTypeIncompatibilityCost slot only",
                   ScoreCalculator::computeBreakdown(c).talkTypeIncompatibilityCost, 60);
    }
    {
        ConferenceSchedule c = makeBase();
        c.rooms[0].unavailableTimeslots = {0};
        addTalk(c, "A", {0}, 0, 0);
        Breakdown b = ScoreCalculator::computeBreakdown(c);
        checkUnits("roomUnavailabilityCost hit", b.roomUnavailabilityCost, 60);
        checkScore("roomUnavailabilityCost score", b.toScore(), -6000000, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        c.rooms[0].unavailableTimeslots = {0};
        addTalk(c, "A", {0}, 3, 0);
        checkUnits("roomUnavailabilityCost miss",
                   ScoreCalculator::computeBreakdown(c).roomUnavailabilityCost, 0);
    }
    // Two slots at the same time.
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);
        addTalk(c, "B", {1}, 1, 0);
        checkUnits("roomConflictCost full overlap",
                   ScoreCalculator::computeBreakdown(c).roomConflictCost, 60);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);
        addTalk(c, "B", {1}, 2, 0);  // s0/s2 overlap 570-600
        checkUnits("roomConflictCost partial overlap",
                   ScoreCalculator::computeBreakdown(c).roomConflictCost, 30);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);
        addTalk(c, "B", {1}, 3, 0);  // disjoint times, same room
        checkUnits("roomConflictCost disjoint",
                   ScoreCalculator::computeBreakdown(c).roomConflictCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        c.speakers[0].unavailableTimeslots = {0};
        c.speakers[1].unavailableTimeslots = {0};
        addTalk(c, "A", {0, 1}, 0, 0);
        checkUnits("speakerUnavailabilityCost two speakers",
                   ScoreCalculator::computeBreakdown(c).speakerUnavailabilityCost, 120);
    }
    // The pair also lacks the pause.
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0, 1}, 0, 0);
        addTalk(c, "B", {0, 1}, 1, 1);
        Breakdown b = ScoreCalculator::computeBreakdown(c);
        checkUnits("speakerConflictCost two shared", b.speakerConflictCost, 120);
        checkUnits("consecutiveTalksPauseCost via overlap", b.consecutiveTalksPauseCost, 120);
        checkScore("speakerConflictCost score", b.toScore(), -(10 * 120 + 120), 0);
    }
    // The prerequisite ends after the talk that needs it starts.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 3, 0);  // prerequisite at s3 (630-690)
        addTalk(c, "B", {1}, 0, 1);          // dependent at s0 (540-600)
        c.talks[1].prerequisiteTalks = {a};
        checkUnits("talkPrerequisiteTalksCost violated",
                   ScoreCalculator::computeBreakdown(c).talkPrerequisiteTalksCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);  // ends 600
        addTalk(c, "B", {1}, 3, 1);          // starts 630
        c.talks[1].prerequisiteTalks = {a};
        checkUnits("talkPrerequisiteTalksCost satisfied",
                   ScoreCalculator::computeBreakdown(c).talkPrerequisiteTalksCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 1, 1);
        c.talks[a].mutuallyExclusiveTalksTags = {"M", "N"};
        c.talks[b].mutuallyExclusiveTalksTags = {"M", "N"};
        checkUnits("mutuallyExclusiveTalksTags",
                   ScoreCalculator::computeBreakdown(c).talkMutuallyExclusiveTalksTagsCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 2, 0);  // 570-630
        addTalk(c, "B", {0}, 3, 1);  // 630-690: gap 0
        checkUnits("consecutiveTalksPauseCost gap 0",
                   ScoreCalculator::computeBreakdown(c).consecutiveTalksPauseCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);  // ends 600
        addTalk(c, "B", {0}, 3, 1);  // starts 630: gap 30 == minimum
        checkUnits("consecutiveTalksPauseCost gap 30 ok",
                   ScoreCalculator::computeBreakdown(c).consecutiveTalksPauseCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        c.minimumConsecutiveTalksPauseInMinutes = 31;
        addTalk(c, "A", {0}, 0, 0);
        addTalk(c, "B", {0}, 3, 1);  // gap 30 < 31
        checkUnits("consecutiveTalksPauseCost configurable minimum",
                   ScoreCalculator::computeBreakdown(c).consecutiveTalksPauseCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);  // day 0
        addTalk(c, "B", {0}, 4, 1);  // day 1: pause exists across days
        checkUnits("consecutiveTalksPauseCost different days",
                   ScoreCalculator::computeBreakdown(c).consecutiveTalksPauseCost, 0);
    }
    // Three risky talks in one slot; two are fine.
    {
        ConferenceSchedule c = makeBase();
        for (int r = 0; r < 3; ++r) {
            int i = addTalk(c, "T" + std::to_string(r), {r}, 0, r);
            c.talks[i].crowdControlRisk = 1;
        }
        checkUnits("crowdControlRiskCost three risk talks",
                   ScoreCalculator::computeBreakdown(c).crowdControlRiskCost, 180);
    }
    {
        ConferenceSchedule c = makeBase();
        for (int r = 0; r < 2; ++r) {
            int i = addTalk(c, "T" + std::to_string(r), {r}, 0, r);
            c.talks[i].crowdControlRisk = 1;
        }
        checkUnits("crowdControlRiskCost paired ok",
                   ScoreCalculator::computeBreakdown(c).crowdControlRiskCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        int i = addTalk(c, "T", {0}, 0, 0);
        c.talks[i].crowdControlRisk = 1;
        checkUnits("crowdControlRiskCost alone ok",
                   ScoreCalculator::computeBreakdown(c).crowdControlRiskCost, 0);
    }
    // The sixteen tag constraints: s0 has {TS}, r0 has {RM}.
    {
        ConferenceSchedule c = makeBase();
        c.timeslots[0].tags = {"TS"};
        c.rooms[0].tags = {"RM"};
        int i = addTalk(c, "A", {0, 1}, 0, 0);
        Talk& t = c.talks[i];
        t.requiredTimeslotTags = {"TS", "X"};  // missing X
        t.prohibitedTimeslotTags = {"TS"};     // prevailing TS
        t.preferredTimeslotTags = {"Y"};       // missing Y
        t.undesiredTimeslotTags = {"TS"};      // prevailing TS
        t.requiredRoomTags = {"RM", "Z"};      // missing Z
        t.prohibitedRoomTags = {"RM"};         // prevailing RM
        t.preferredRoomTags = {"W"};           // missing W
        t.undesiredRoomTags = {"RM"};          // prevailing RM
        Speaker& k0 = c.speakers[0];
        k0.requiredTimeslotTags = {"X"};         // missing
        k0.prohibitedTimeslotTags = {"TS"};      // prevailing
        k0.preferredTimeslotTags = {"TS", "Y"};  // missing Y only
        k0.undesiredTimeslotTags = {"TS"};       // prevailing
        Speaker& k1 = c.speakers[1];
        k1.requiredRoomTags = {"Z", "W"};  // missing both
        k1.prohibitedRoomTags = {"RM"};    // prevailing
        k1.preferredRoomTags = {"W"};      // missing
        k1.undesiredRoomTags = {"RM"};     // prevailing
        Breakdown b = ScoreCalculator::computeBreakdown(c);
        checkUnits("talkRequiredTimeslotTagsCost", b.talkRequiredTimeslotTagsCost, 60);
        checkUnits("talkProhibitedTimeslotTagsCost", b.talkProhibitedTimeslotTagsCost, 60);
        checkUnits("talkPreferredTimeslotTagsCost", b.talkPreferredTimeslotTagsCost, 60);
        checkUnits("talkUndesiredTimeslotTagsCost", b.talkUndesiredTimeslotTagsCost, 60);
        checkUnits("talkRequiredRoomTagsCost", b.talkRequiredRoomTagsCost, 60);
        checkUnits("talkProhibitedRoomTagsCost", b.talkProhibitedRoomTagsCost, 60);
        checkUnits("talkPreferredRoomTagsCost", b.talkPreferredRoomTagsCost, 60);
        checkUnits("talkUndesiredRoomTagsCost", b.talkUndesiredRoomTagsCost, 60);
        checkUnits("speakerRequiredTimeslotTagsCost", b.speakerRequiredTimeslotTagsCost, 60);
        checkUnits("speakerProhibitedTimeslotTagsCost", b.speakerProhibitedTimeslotTagsCost, 60);
        checkUnits("speakerPreferredTimeslotTagsCost", b.speakerPreferredTimeslotTagsCost, 60);
        checkUnits("speakerUndesiredTimeslotTagsCost", b.speakerUndesiredTimeslotTagsCost, 60);
        checkUnits("speakerRequiredRoomTagsCost (2 tags)", b.speakerRequiredRoomTagsCost, 120);
        checkUnits("speakerProhibitedRoomTagsCost", b.speakerProhibitedRoomTagsCost, 60);
        checkUnits("speakerPreferredRoomTagsCost", b.speakerPreferredRoomTagsCost, 60);
        checkUnits("speakerUndesiredRoomTagsCost", b.speakerUndesiredRoomTagsCost, 60);
    }
    // The slot has no tags, so every required tag is missing.
    {
        ConferenceSchedule c = makeBase();
        int i = addTalk(c, "A", {}, 0, 0);
        c.talks[i].requiredTimeslotTags = {"X", "Y", "Z"};
        checkUnits("talkRequiredTimeslotTagsCost all missing",
                   ScoreCalculator::computeBreakdown(c).talkRequiredTimeslotTagsCost, 180);
    }
    // Theme conflict, room change, and theme with audience, on one overlapping pair in different
    // rooms.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 1, 1);
        c.talks[a].themeTrackTags = {"AI"};
        c.talks[b].themeTrackTags = {"AI"};
        c.talks[a].audienceTypes = {"Dev"};
        c.talks[b].audienceTypes = {"Dev"};
        Breakdown bd = ScoreCalculator::computeBreakdown(c);
        checkUnits("themeTrackConflictCost", bd.themeTrackConflictCost, 60);
        checkUnits("themeTrackRoomChangeCost", bd.themeTrackRoomChangeCost, 120);
        checkUnits("audienceTypeThemeTrackConflictCost", bd.audienceTypeThemeTrackConflictCost, 60);
        checkUnits("audienceTypeDiversityCost (different slots)", bd.audienceTypeDiversityCost, 0);
    }
    // The same room: no room change.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 3, 0);  // disjoint times, same room
        c.talks[a].themeTrackTags = {"AI"};
        c.talks[b].themeTrackTags = {"AI"};
        checkUnits("themeTrackRoomChangeCost same room",
                   ScoreCalculator::computeBreakdown(c).themeTrackRoomChangeCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 2, 1);  // overlap 30
        c.talks[a].sectorTags = {"Fin", "Gov"};
        c.talks[b].sectorTags = {"Fin", "Gov"};
        checkUnits("sectorConflictCost two sectors",
                   ScoreCalculator::computeBreakdown(c).sectorConflictCost, 60);
    }
    // The three rewards.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 0, 1);  // same slot, different rooms
        c.talks[a].audienceTypes = {"Dev"};
        c.talks[b].audienceTypes = {"Dev"};
        c.talks[a].audienceLevel = 1;
        c.talks[b].audienceLevel = 2;
        c.talks[b].language = "de";
        Breakdown bd = ScoreCalculator::computeBreakdown(c);
        checkUnits("audienceTypeDiversityCost", bd.audienceTypeDiversityCost, 60);
        checkUnits("audienceLevelDiversityCost", bd.audienceLevelDiversityCost, 60);
        checkUnits("languageDiversityCost", bd.languageDiversityCost, 60);
        // 60 + 60 + 10 x 60.
        checkScore("diversity rewards score", bd.toScore(), 0, 720);
    }
    // The lower level ends after the higher level starts.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 3, 0);  // level 1 at 630-690
        int b = addTalk(c, "B", {1}, 0, 1);  // level 2 at 540-600
        c.talks[a].audienceLevel = 1;
        c.talks[b].audienceLevel = 2;
        c.talks[a].contentTags = {"CT"};
        c.talks[b].contentTags = {"CT"};
        checkUnits("contentAudienceLevelFlowViolationCost",
                   ScoreCalculator::computeBreakdown(c).contentAudienceLevelFlowViolationCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);  // level 1 ends 600
        int b = addTalk(c, "B", {1}, 3, 1);  // level 2 starts 630
        c.talks[a].audienceLevel = 1;
        c.talks[b].audienceLevel = 2;
        c.talks[a].contentTags = {"CT"};
        c.talks[b].contentTags = {"CT"};
        checkUnits("flow satisfied (lower level first)",
                   ScoreCalculator::computeBreakdown(c).contentAudienceLevelFlowViolationCost, 0);
    }
    // Equal levels, so the flow constraint stays 0.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);
        int b = addTalk(c, "B", {1}, 1, 1);
        c.talks[a].contentTags = {"CT"};
        c.talks[b].contentTags = {"CT"};
        Breakdown bd = ScoreCalculator::computeBreakdown(c);
        checkUnits("contentConflictCost", bd.contentConflictCost, 60);
        checkUnits("flow quiet on equal levels", bd.contentAudienceLevelFlowViolationCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);  // day 0
        int b = addTalk(c, "B", {1}, 4, 1);  // day 1
        c.talks[a].contentTags = {"CT"};
        c.talks[b].contentTags = {"CT"};
        c.talks[a].themeTrackTags = {"AI"};
        c.talks[b].themeTrackTags = {"AI"};
        checkUnits("differentDayTalksCost theme+content",
                   ScoreCalculator::computeBreakdown(c).differentDayTalksCost, 240);
    }
    // The more popular talk is in the smaller room.
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 2);  // fav 10, capacity 300
        int b = addTalk(c, "B", {1}, 3, 0);  // fav 20, capacity 100
        c.talks[a].favoriteCount = 10;
        c.talks[b].favoriteCount = 20;
        checkUnits("popularTalksRoomSizeCost violated",
                   ScoreCalculator::computeBreakdown(c).popularTalksRoomSizeCost, 120);
    }
    {
        ConferenceSchedule c = makeBase();
        int a = addTalk(c, "A", {0}, 0, 0);  // fav 10, capacity 100
        int b = addTalk(c, "B", {1}, 3, 2);  // fav 20, capacity 300
        c.talks[a].favoriteCount = 10;
        c.talks[b].favoriteCount = 20;
        checkUnits("popularTalksRoomSizeCost satisfied",
                   ScoreCalculator::computeBreakdown(c).popularTalksRoomSizeCost, 0);
    }
    // Days 0 and 2: one day of 480 minutes.
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);  // day 0
        addTalk(c, "B", {0}, 5, 1);  // day 2
        checkUnits("speakerMakespanCost span 2",
                   ScoreCalculator::computeBreakdown(c).speakerMakespanCost, 480);
    }
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);  // day 0
        addTalk(c, "B", {0}, 4, 1);  // day 1: span 1 is fine
        checkUnits("speakerMakespanCost span 1 ok",
                   ScoreCalculator::computeBreakdown(c).speakerMakespanCost, 0);
    }
    {
        ConferenceSchedule c = makeBase();
        c.speakers[0].unavailableTimeslots = {0};
        addTalk(c, "A", {0}, 0, 0);
        addTalk(c, "B", {0});  // unassigned, would conflict if placed
        checkScore("unassigned contributes nothing", ScoreCalculator::score(c), -6000, 0);
    }
    // Pinned talks are scored like any other.
    {
        ConferenceSchedule c = makeBase();
        addTalk(c, "A", {0}, 0, 0);
        c.talks.back().pinned = true;
        addTalk(c, "B", {1}, 1, 0);
        checkScore("pinned talk still scored", ScoreCalculator::score(c), -60000, 0);
    }
    std::printf("\n");
}

// A random instance that touches every constraint.
ConferenceSchedule buildRandomInstance(int talkCount, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    ConferenceSchedule c;
    c.name = "random";
    c.talkTypes = {"B", "L"};
    const std::vector<std::string> themes = {"AI", "Cloud", "Opt"};
    const std::vector<std::string> sectors = {"Fin", "Gov"};
    const std::vector<std::string> audiences = {"Dev", "Ops", "Mgr"};
    const std::vector<std::string> contents = {"C1", "C2", "C3", "C4"};
    const std::vector<std::string> slotTags = {"Morning", "After lunch"};
    const std::vector<std::string> roomTags = {"Recorded", "Large"};
    const std::vector<std::string> languages = {"en", "de"};

    // Eight slots over two days; two are "L"-typed, some tagged.
    for (int d = 0; d < 2; ++d) {
        for (int p = 0; p < 4; ++p) {
            Timeslot t;
            t.id = "s" + std::to_string(d * 4 + p);
            // 10-minute gaps between 40-minute slots: near misses for the pause.
            t.startMinute = d * 1440 + 540 + 50 * p;
            t.endMinute = t.startMinute + 40;
            t.talkTypes = (p == 3) ? std::vector<int>{1} : std::vector<int>{0, 1};
            if (rng() % 3 == 0) t.tags = {slotTags[rng() % slotTags.size()]};
            c.timeslots.push_back(std::move(t));
        }
    }
    for (int r = 0; r < 4; ++r) {
        Room room;
        room.id = "r" + std::to_string(r);
        room.capacity = 100 + 100 * static_cast<int>(rng() % 4);
        room.talkTypes = (r == 3) ? std::vector<int>{1} : std::vector<int>{0, 1};
        if (rng() % 2 == 0) room.tags = {roomTags[rng() % roomTags.size()]};
        if (rng() % 3 == 0)
            room.unavailableTimeslots = {static_cast<int>(rng() % c.timeslots.size())};
        c.rooms.push_back(std::move(room));
    }
    for (int k = 0; k < 8; ++k) {
        Speaker s;
        s.id = "k" + std::to_string(k);
        s.name = s.id;
        if (rng() % 3 == 0) s.unavailableTimeslots = {static_cast<int>(rng() % c.timeslots.size())};
        if (rng() % 3 == 0) s.undesiredTimeslotTags = {slotTags[rng() % slotTags.size()]};
        if (rng() % 4 == 0) s.requiredRoomTags = {roomTags[rng() % roomTags.size()]};
        if (rng() % 4 == 0) s.preferredTimeslotTags = {slotTags[rng() % slotTags.size()]};
        if (rng() % 5 == 0) s.prohibitedTimeslotTags = {slotTags[rng() % slotTags.size()]};
        c.speakers.push_back(std::move(s));
    }
    for (int i = 0; i < talkCount; ++i) {
        Talk t;
        t.code = "T" + std::to_string(i);
        t.talkType = static_cast<int>(rng() % 2);
        t.speakers = {static_cast<int>(rng() % c.speakers.size())};
        if (rng() % 3 == 0) {
            int other = static_cast<int>(rng() % c.speakers.size());
            if (other != t.speakers[0]) t.speakers.push_back(other);
        }
        t.themeTrackTags = {themes[rng() % themes.size()]};
        t.sectorTags = {sectors[rng() % sectors.size()]};
        t.audienceTypes = {audiences[rng() % audiences.size()]};
        t.audienceLevel = 1 + static_cast<int>(rng() % 3);
        t.contentTags = {contents[rng() % contents.size()]};
        t.language = languages[rng() % languages.size()];
        t.favoriteCount = static_cast<int>(rng() % 1000);
        t.crowdControlRisk = (rng() % 4 == 0) ? 1 : 0;
        if (rng() % 4 == 0) t.mutuallyExclusiveTalksTags = {contents[rng() % contents.size()]};
        if (i > 0 && rng() % 4 == 0) t.prerequisiteTalks = {static_cast<int>(rng() % i)};
        if (rng() % 4 == 0) t.requiredTimeslotTags = {slotTags[rng() % slotTags.size()]};
        if (rng() % 4 == 0) t.undesiredRoomTags = {roomTags[rng() % roomTags.size()]};
        if (rng() % 5 == 0) t.preferredRoomTags = {roomTags[rng() % roomTags.size()]};
        if (rng() % 5 == 0) t.prohibitedRoomTags = {roomTags[rng() % roomTags.size()]};
        c.talks.push_back(std::move(t));
    }
    return c;
}

// Random walk of change and swap moves: incremental == full recompute, and the shared tallies' hot
// talks == those of fresh tallies.
void verifyIncremental() {
    std::printf("== (b) Verifying incremental scoring == full recompute ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 24, /*seed*/ 7);
    ScoreCalculator::prepare(c);  // the assembly requires it

    DecomposedCalculator calc;
    addDefaultConstraints(calc);
    optimaru::Editor<ConferenceSchedule> editor(c, calc);
    const BreakdownProjection* tallies = calc.shared_context<BreakdownProjection>();
    check(tallies != nullptr, "the default assembly binds the shared tallies");
    ConferenceSchedule shadow = c;

    std::mt19937_64 rng(123);
    const int talkCount = c.talkCount();
    const int value_count = c.slotRoomCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    int hotMismatches = 0;
    const int steps = 3000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A tenth of the moves unassign the talk.
            const int talk = static_cast<int>(rng() % talkCount);
            const int value = (unit(rng) < 0.10) ? -1 : static_cast<int>(rng() % value_count);
            editor.assign(talk, value);
        } else {
            const int a = static_cast<int>(rng() % talkCount);
            const int b = static_cast<int>(rng() % talkCount);
            const int va = c.talks[a].slotRoom;
            const int vb = c.talks[b].slotRoom;
            editor.assign(a, vb);
            editor.assign(b, va);
        }
        for (int i = 0; i < talkCount; ++i) shadow.talks[i].slotRoom = c.talks[i].slotRoom;
        const Score full = ScoreCalculator::score(shadow);
        const Score incremental = editor.score();
        ConferenceTallies fresh;
        fresh.reset(shadow);
        for (int i = 0; i < talkCount; ++i)
            hotMismatches += tallies->isHotTalk(i) != fresh.isHotTalk(i) ? 1 : 0;
        if (full.hard != incremental.hard || std::fabs(full.soft - incremental.soft) > 1e-9) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    check(hotMismatches == 0,
          std::to_string(steps) + " random moves, the assembly's hot talks == fresh tallies");
    std::printf("\n");
}

// The terms of a Breakdown.
#define CS_BREAKDOWN_TERMS(X)                \
    X(talkTypeIncompatibilityCost)           \
    X(roomUnavailabilityCost)                \
    X(roomConflictCost)                      \
    X(speakerUnavailabilityCost)             \
    X(speakerConflictCost)                   \
    X(talkPrerequisiteTalksCost)             \
    X(talkMutuallyExclusiveTalksTagsCost)    \
    X(consecutiveTalksPauseCost)             \
    X(crowdControlRiskCost)                  \
    X(speakerRequiredTimeslotTagsCost)       \
    X(speakerProhibitedTimeslotTagsCost)     \
    X(talkRequiredTimeslotTagsCost)          \
    X(talkProhibitedTimeslotTagsCost)        \
    X(speakerRequiredRoomTagsCost)           \
    X(speakerProhibitedRoomTagsCost)         \
    X(talkRequiredRoomTagsCost)              \
    X(talkProhibitedRoomTagsCost)            \
    X(themeTrackConflictCost)                \
    X(themeTrackRoomChangeCost)              \
    X(sectorConflictCost)                    \
    X(audienceTypeThemeTrackConflictCost)    \
    X(contentAudienceLevelFlowViolationCost) \
    X(contentConflictCost)                   \
    X(differentDayTalksCost)                 \
    X(popularTalksRoomSizeCost)              \
    X(speakerPreferredTimeslotTagsCost)      \
    X(speakerUndesiredTimeslotTagsCost)      \
    X(talkPreferredTimeslotTagsCost)         \
    X(talkUndesiredTimeslotTagsCost)         \
    X(speakerPreferredRoomTagsCost)          \
    X(speakerUndesiredRoomTagsCost)          \
    X(talkPreferredRoomTagsCost)             \
    X(talkUndesiredRoomTagsCost)             \
    X(speakerMakespanCost)                   \
    X(audienceTypeDiversityCost)             \
    X(audienceLevelDiversityCost)            \
    X(languageDiversityCost)

// The terms that differ, by name.
std::string breakdownDifference(const Breakdown& actual, const Breakdown& expected) {
    std::string differs;
#define CS_COMPARE_TERM(term)                                                            \
    if (actual.term != expected.term) {                                                  \
        differs += std::string(differs.empty() ? "" : ", ") + #term + " " +              \
                   std::to_string(actual.term) + " != " + std::to_string(expected.term); \
    }
    CS_BREAKDOWN_TERMS(CS_COMPARE_TERM)
#undef CS_COMPARE_TERM
    return differs;
}

// Random walk of joins and leaves: every term == the full recompute's. The weighted total would
// miss two swapped terms of equal weight.
void verifyTalliesPerTerm() {
    std::printf("== (b) Verifying every tallies term == full recompute ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 24, /*seed*/ 11);
    ScoreCalculator::prepare(c);
    ConferenceTallies tallies;
    tallies.reset(c);

    std::mt19937_64 rng(321);
    const int talkCount = c.talkCount();
    const int valueCount = c.slotRoomCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    const auto place = [&](int talk, int value) {
        if (value < 0) {
            tallies.retract(talk);
        } else {
            tallies.insert(talk, value);
        }
        c.talks[talk].slotRoom = value;
    };

    int mismatches = 0;
    const int steps = 2000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            const int talk = static_cast<int>(rng() % talkCount);
            place(talk, unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % valueCount));
        } else {
            const int a = static_cast<int>(rng() % talkCount);
            const int b = static_cast<int>(rng() % talkCount);
            const int va = c.talks[a].slotRoom;
            const int vb = c.talks[b].slotRoom;
            place(a, vb);
            place(b, va);
        }
        const std::string differs =
                breakdownDifference(tallies.breakdown(), ScoreCalculator::breakdownOfPrepared(c));
        if (!differs.empty() && ++mismatches <= 3) {
            std::printf("  MISMATCH @step %d: %s\n", step, differs.c_str());
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, every term == full recompute");

    // A leave counts only while the talk still holds that value, so a join heard first gives the
    // same result.
    BreakdownProjection projection;
    projection.resetOnce(c);
    int talk = 0;
    while (talk < talkCount && c.talks[talk].slotRoom < 0) ++talk;
    check(talk < talkCount, "the walk leaves a talk assigned");
    if (talk < talkCount) {
        const int from = c.talks[talk].slotRoom;
        const int to = (from + 1) % valueCount;
        projection.on_member_changed(to, talk, /*joined*/ true);
        projection.on_member_changed(from, talk, /*joined*/ false);
        c.talks[talk].slotRoom = to;
        check(breakdownDifference(projection.breakdown(), ScoreCalculator::breakdownOfPrepared(c))
                      .empty(),
              "a join heard before the leave of the same move");
    }
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (c) FULL_ASSERT solve ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    // Kick early, so that ScoreChecks::Full covers ruin and recreate too.
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;

    bool corrupted = false;
    Score final{};
    try {
        Solver solver(config);
        solver.solve(c);
        final = c.score;
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreCorruptionError: %s\n", e.what());
    }
    check(!corrupted, "2s FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(c);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned talks keep their place, and an easy instance reaches hard 0 with every talk assigned.
void verifyPinnedSolve() {
    std::printf("== (d) Pinned talk survives a solve ==\n");
    ConferenceSchedule c = makeBase();
    // Nine talks of four speakers in 6 slots x 3 rooms.
    for (int i = 0; i < 9; ++i) addTalk(c, ("P" + std::to_string(i)).c_str(), {i % 4});
    const int pinnedValue = c.slotRoomOf(/*slot*/ 3, /*room*/ 2);
    c.talks[0].slotRoom = pinnedValue;
    c.talks[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.seed = 5;
    Solver solver(config);
    solver.solve(c);

    check(c.talks[0].slotRoom == pinnedValue, "pinned talk kept its slotRoom");
    bool allAssigned = true;
    for (const Talk& talk : c.talks) {
        if (talk.slotRoom < 0) allAssigned = false;
    }
    check(allAssigned, "every talk assigned after the solve");
    check(c.score.hard == 0, "easy instance reaches 0hard");
    std::printf("\n");
}

}  // namespace

int main() {
    verifyConstraints();
    verifyIncremental();
    verifyTalliesPerTerm();
    verifyFullAssertSolve();
    verifyPinnedSolve();

    if (failures == 0) {
        std::printf("All conference-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d conference-scheduling check(s) FAILED.\n", failures);
    return 1;
}
