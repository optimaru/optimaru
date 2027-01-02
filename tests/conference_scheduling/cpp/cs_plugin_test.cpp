// Tests of the constraint assembly (cs/constraints.hpp): scores, incremental updates,
// hand-calculated raw costs, repeats and knobs.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/solver.hpp"
#include "cs_fixtures.hpp"
#include "cs_reference.hpp"
#include "optimaru/solution/editor.hpp"

using namespace cs;
using namespace cs_test;

namespace {

using optimaru::testing::sameScore;
using optimaru::testing::throwsInvalid;

Score scoreWith(DecomposedCalculator& calculator, ConferenceSchedule& c) {
    ScoreCalculator::prepare(c);  // idempotent; the components require it
    calculator.rebuild(c);
    return calculator.score();
}

void verifyAssemblyParity() {
    std::printf("== (a) Default assembly == the reference ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 24, /*seed*/ 7);
    ScoreCalculator::prepare(c);

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);

    std::mt19937_64 rng(99);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    int mismatches = 0;
    const int rounds = 150;
    for (int round = 0; round < rounds; ++round) {
        for (Talk& talk : c.talks) {
            talk.slotRoom = unit(rng) < 0.10 ? -1 : static_cast<int>(rng() % c.slotRoomCount());
        }
        const Score plugin = scoreWith(calculator, c);
        const Score full = reference::score(c);
        if (!sameScore(plugin, full)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @round %d: plugin=%s full=%s\n", round,
                            plugin.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(rounds) + " random assignments score identically");
    std::printf("\n");
}

void verifyIncremental() {
    std::printf("== (b) Every constraint, incremental == a fresh assembly ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 11);
    ScoreCalculator::prepare(c);

    DecomposedCalculator calculator;
    everyConstraint().into(calculator);
    optimaru::Editor<ConferenceSchedule> editor(c, calculator);
    ConferenceSchedule shadow = c;

    std::mt19937_64 rng(123);
    const int talkCount = c.talkCount();
    const int value_count = c.slotRoomCount();
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    int mismatches = 0;
    const int steps = 400;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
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
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        const Score full = scoreWith(fresh, shadow);
        const Score incremental = editor.score();
        if (!sameScore(full, incremental)) {
            if (++mismatches <= 3) {
                std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                            incremental.str().c_str(), full.str().c_str());
            }
        }
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, incremental == full recompute");
    std::printf("\n");
}

void verifyOverrides() {
    std::printf("== (c) Weight / level overrides ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 17);
    ScoreCalculator::prepare(c);
    std::mt19937_64 rng(9);
    for (Talk& talk : c.talks) talk.slotRoom = static_cast<int>(rng() % c.slotRoomCount());
    const Breakdown b = reference::count(c);

    {
        DecomposedCalculator calculator;
        calculator.emplace<RoomConflictCost>(1.0);
        const Score score = scoreWith(calculator, c);
        check(score.hard == -b.roomConflictCost, "roomConflictCost re-weighted to 1");
    }
    {
        DecomposedCalculator calculator;
        auto component = std::make_unique<RoomConflictCost>(1.0);
        component->level = optimaru::Level::Soft;
        calculator.add(std::move(component));
        const Score score = scoreWith(calculator, c);
        check(score.hard == 0 &&
                      std::fabs(score.soft + static_cast<double>(b.roomConflictCost)) < 1e-6,
              "roomConflictCost demoted to soft");
    }
    {
        // A reward with another weight stays a reward.
        DecomposedCalculator calculator;
        calculator.emplace<LanguageDiversityCost>(20.0);
        const Score score = scoreWith(calculator, c);
        check(std::fabs(score.soft - 20.0 * static_cast<double>(b.languageDiversityCost)) < 1e-6,
              "languageDiversityCost stays a reward when re-weighted");
    }
    std::printf("\n");
}

void verifyConstraintTotals() {
    std::printf("== (d) constraintTotals() explains the score ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 19);
    ScoreCalculator::prepare(c);
    std::mt19937_64 rng(5);
    for (Talk& talk : c.talks) talk.slotRoom = static_cast<int>(rng() % c.slotRoomCount());

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    const Score score = scoreWith(calculator, c);

    double hard = 0.0;
    double soft = 0.0;
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals())
        (total.is_hard ? hard : soft) += total.cost;
    check(std::fabs(-hard - static_cast<double>(score.hard)) < 1e-6 &&
                  std::fabs(-soft - score.soft) < 1e-6,
          "per-constraint totals sum to the reported score");
    check(calculator.constraint_totals().size() == defaultConstraints().info().size(),
          "one total per assembled component");
    std::printf("\n");
}

void verifyFullAssertSolve() {
    std::printf("== (e) FULL_ASSERT solve, every constraint and every move ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 12, /*seed*/ 11);

    Solver::Config config;
    config.time_limit = std::chrono::seconds(2);
    config.step_limit = 5000;
    config.seed = 3;
    config.score_checks = optimaru::ScoreChecks::Full;
    config.ruin_recreate_unimproved_step_trigger = 200;
    config.ruin_recreate_polish_steps = 100;
    turnOnEveryMove(config);

    DecomposedCalculator calculator;
    everyConstraint().into(calculator);

    bool corrupted = false;
    try {
        Solver solver(config);
        solver.solve(c, calculator);
    } catch (const optimaru::ScoreMismatchError& e) {
        corrupted = true;
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT plugin solve without score corruption");
    if (!corrupted) {
        DecomposedCalculator fresh;
        everyConstraint().into(fresh);
        check(sameScore(c.score, scoreWith(fresh, c)), "the reported score == a fresh assembly's");
    }
    std::printf("\n");
}

// One talk type, three rooms (capacity 100 / 200 / 300) and six timeslots. A fixture lists its
// non-zero raw costs; every other constraint must read 0.
//
//   s0 540-600 (day 0)          s1 540-600 (day 0, the same time)
//   s2 570-630 (overlaps s0/s1 by 30)
//   s3 630-690 (touches s2)
//   s4 1980-2040 (day 1)        s5 3420-3480 (day 2)
ConferenceSchedule rawBase() {
    ConferenceSchedule c;
    c.name = "raw";
    c.talkTypes = {"B"};
    const std::int64_t times[6][2] = {{540, 600}, {540, 600},   {570, 630},
                                      {630, 690}, {1980, 2040}, {3420, 3480}};
    for (int s = 0; s < 6; ++s) {
        Timeslot t;
        t.id = "s" + std::to_string(s);
        t.startMinute = times[s][0];
        t.endMinute = times[s][1];
        t.talkTypes = {0};
        c.timeslots.push_back(std::move(t));
    }
    for (int r = 0; r < 3; ++r) {
        Room room;
        room.id = "r" + std::to_string(r);
        room.capacity = 100 * (r + 1);
        room.talkTypes = {0};
        c.rooms.push_back(std::move(room));
    }
    for (int k = 0; k < 4; ++k) {
        Speaker speaker;
        speaker.id = "k" + std::to_string(k);
        speaker.name = speaker.id;
        c.speakers.push_back(std::move(speaker));
    }
    return c;
}

Talk& placeTalk(ConferenceSchedule& c, std::vector<int> speakers, int slot, int room) {
    Talk t;
    t.code = "T" + std::to_string(c.talks.size());
    t.talkType = 0;
    t.speakers = std::move(speakers);
    t.language = "en";
    t.slotRoom = c.slotRoomOf(slot, room);
    c.talks.push_back(std::move(t));
    return c.talks.back();
}

// The raw cost of every constraint that is on by default, by registry name.
std::map<std::string, double> rawCosts(ConferenceSchedule& c) {
    ScoreCalculator::prepare(c);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(c);
    calculator.score();
    std::map<std::string, double> raw;
    for (const auto& entry : calculator.constraint_costs()) {
        if (entry.weight == 0.0) continue;
        for (double cost : entry.unit_costs) raw[entry.name] += cost;
    }
    return raw;
}

void checkRaw(ConferenceSchedule c, const std::map<std::string, double>& expected,
              const std::string& label) {
    const std::map<std::string, double> raw = rawCosts(c);
    bool ok = true;
    for (const auto& [name, value] : expected)
        ok = ok && raw.count(name) == 1;  // a misspelt name fails too
    for (const auto& [name, value] : raw) {
        const auto it = expected.find(name);
        const double want = it == expected.end() ? 0.0 : it->second;
        if (value != want) {
            ok = false;
            std::printf("    %s: raw %g, expected %g\n", name.c_str(), value, want);
        }
    }
    check(ok, label);
}

void verifyRawCostsByHand() {
    std::printf("== (f) Raw costs by hand, positive and zero ==\n");
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0);
        placeTalk(c, {1}, 3, 1);
        checkRaw(c, {}, "a quiet schedule: every raw cost is 0");
    }
    // An "L" talk in a "B"-only slot and room: max(60, 1) for each.
    {
        ConferenceSchedule c = rawBase();
        c.talkTypes.push_back("L");
        placeTalk(c, {0}, 0, 0).talkType = 1;
        checkRaw(c, {{"talkTypeIncompatibilityCost", 120.0}},
                 "talkTypeIncompatibilityCost: 2 x 60 (slot and room)");
        c.rooms[0].talkTypes = {0, 1};
        checkRaw(c, {{"talkTypeIncompatibilityCost", 60.0}},
                 "talkTypeIncompatibilityCost: 60 (slot only)");
        c.timeslots[0].talkTypes = {0, 1};
        checkRaw(c, {}, "talkTypeIncompatibilityCost: 0 once both admit L");
    }
    // r0 is closed in s0.
    {
        ConferenceSchedule c = rawBase();
        c.rooms[0].unavailableTimeslots = {0};
        placeTalk(c, {0}, 0, 0);
        checkRaw(c, {{"roomUnavailabilityCost", 60.0}},
                 "roomUnavailabilityCost: 60 in the closed slot");
        c.talks[0].slotRoom = c.slotRoomOf(3, 0);
        checkRaw(c, {}, "roomUnavailabilityCost: 0 in an open slot");
    }
    // s0 and s2 overlap by 30 minutes in r0.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0);
        placeTalk(c, {1}, 2, 0);
        checkRaw(c, {{"roomConflictCost", 30.0}}, "roomConflictCost: 30 overlapping minutes");
        c.talks[1].slotRoom = c.slotRoomOf(3, 0);
        checkRaw(c, {}, "roomConflictCost: 0 back to back in one room");
        c.talks[1].slotRoom = c.slotRoomOf(1, 0);
        c.talks[1].pinned = true;
        checkRaw(c, {{"roomConflictCost", 60.0}}, "roomConflictCost: a pinned talk counts");
        c.talks[1].slotRoom = -1;
        checkRaw(c, {}, "an unassigned talk contributes nothing");
    }
    // Both speakers are unavailable in s0.
    {
        ConferenceSchedule c = rawBase();
        c.speakers[0].unavailableTimeslots = {0};
        c.speakers[1].unavailableTimeslots = {0};
        placeTalk(c, {0, 1}, 0, 0);
        checkRaw(c, {{"speakerUnavailabilityCost", 120.0}},
                 "speakerUnavailabilityCost: 2 speakers x 60");
        c.speakers[0].unavailableTimeslots = {1};
        c.speakers[1].unavailableTimeslots = {1};
        checkRaw(c, {}, "speakerUnavailabilityCost: 0 when they are free");
    }
    // Two shared speakers, 60 minutes of overlap. The pair also lacks the pause (60 + 60).
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0, 1}, 0, 0);
        placeTalk(c, {0, 1}, 1, 1);
        checkRaw(c, {{"speakerConflictCost", 120.0}, {"consecutiveTalksPauseCost", 120.0}},
                 "speakerConflictCost: 2 shared x 60 (+ pause 120)");
        c.talks[1].slotRoom = c.slotRoomOf(4, 1);  // the next day
        checkRaw(c, {}, "speakerConflictCost: 0 on different days");
    }
    // The prerequisite (s3) ends after the talk that needs it (s0) starts: 60 + 60.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 3, 0);
        placeTalk(c, {1}, 0, 1).prerequisiteTalks = {0};
        checkRaw(c, {{"talkPrerequisiteTalksCost", 120.0}},
                 "talkPrerequisiteTalksCost: combined 120");
        c.talks[0].slotRoom = c.slotRoomOf(0, 0);
        c.talks[1].slotRoom = c.slotRoomOf(3, 1);
        checkRaw(c, {}, "talkPrerequisiteTalksCost: 0 in order");
    }
    // 2 shared tags x 60.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0).mutuallyExclusiveTalksTags = {"M", "N"};
        placeTalk(c, {1}, 1, 1).mutuallyExclusiveTalksTags = {"M", "N"};
        checkRaw(c, {{"talkMutuallyExclusiveTalksTagsCost", 120.0}},
                 "talkMutuallyExclusiveTalksTagsCost: 2 x 60");
        c.talks[1].slotRoom = c.slotRoomOf(3, 1);
        checkRaw(c, {}, "talkMutuallyExclusiveTalksTagsCost: 0 apart");
    }
    // s3 starts when s2 ends (gap 0 < 30).
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 2, 0);
        placeTalk(c, {0}, 3, 1);
        checkRaw(c, {{"consecutiveTalksPauseCost", 120.0}},
                 "consecutiveTalksPauseCost: gap 0, combined 120");
        c.talks[0].slotRoom = c.slotRoomOf(0, 0);  // gap 30 == the minimum
        checkRaw(c, {}, "consecutiveTalksPauseCost: 0 with a 30-minute gap");
        c.minimumConsecutiveTalksPauseInMinutes = 31;
        checkRaw(c, {{"consecutiveTalksPauseCost", 120.0}},
                 "consecutiveTalksPauseCost: the minimum of the schedule");
    }
    // Three risky talks in s0: 3 x 60. Two are fine.
    {
        ConferenceSchedule c = rawBase();
        for (int r = 0; r < 3; ++r) placeTalk(c, {r}, 0, r).crowdControlRisk = 1;
        checkRaw(c, {{"crowdControlRiskCost", 180.0}},
                 "crowdControlRiskCost: three risky talks, 3 x 60");
        c.talks[2].crowdControlRisk = 0;
        checkRaw(c, {}, "crowdControlRiskCost: 0 with two risky talks");
    }
    // The sixteen tag constraints: s0 has {TS}, r0 has {RM}. Each missing or unwanted tag costs 60.
    // k1 misses two required room tags.
    {
        ConferenceSchedule c = rawBase();
        c.timeslots[0].tags = {"TS"};
        c.rooms[0].tags = {"RM"};
        Talk& t = placeTalk(c, {0, 1}, 0, 0);
        t.requiredTimeslotTags = {"TS", "X"};
        t.prohibitedTimeslotTags = {"TS"};
        t.preferredTimeslotTags = {"Y"};
        t.undesiredTimeslotTags = {"TS"};
        t.requiredRoomTags = {"RM", "Z"};
        t.prohibitedRoomTags = {"RM"};
        t.preferredRoomTags = {"W"};
        t.undesiredRoomTags = {"RM"};
        Speaker& k0 = c.speakers[0];
        k0.requiredTimeslotTags = {"X"};
        k0.prohibitedTimeslotTags = {"TS"};
        k0.preferredTimeslotTags = {"TS", "Y"};
        k0.undesiredTimeslotTags = {"TS"};
        Speaker& k1 = c.speakers[1];
        k1.requiredRoomTags = {"Z", "W"};
        k1.prohibitedRoomTags = {"RM"};
        k1.preferredRoomTags = {"W"};
        k1.undesiredRoomTags = {"RM"};
        checkRaw(c,
                 {{"talkRequiredTimeslotTagsCost", 60.0},
                  {"talkProhibitedTimeslotTagsCost", 60.0},
                  {"talkPreferredTimeslotTagsCost", 60.0},
                  {"talkUndesiredTimeslotTagsCost", 60.0},
                  {"talkRequiredRoomTagsCost", 60.0},
                  {"talkProhibitedRoomTagsCost", 60.0},
                  {"talkPreferredRoomTagsCost", 60.0},
                  {"talkUndesiredRoomTagsCost", 60.0},
                  {"speakerRequiredTimeslotTagsCost", 60.0},
                  {"speakerProhibitedTimeslotTagsCost", 60.0},
                  {"speakerPreferredTimeslotTagsCost", 60.0},
                  {"speakerUndesiredTimeslotTagsCost", 60.0},
                  {"speakerRequiredRoomTagsCost", 120.0},
                  {"speakerProhibitedRoomTagsCost", 60.0},
                  {"speakerPreferredRoomTagsCost", 60.0},
                  {"speakerUndesiredRoomTagsCost", 60.0}},
                 "the 16 tag constraints: 60 each, 120 for 2 missing tags");
    }
    {
        // Every tag wish is met.
        ConferenceSchedule c = rawBase();
        c.timeslots[0].tags = {"TS"};
        c.rooms[0].tags = {"RM"};
        Talk& t = placeTalk(c, {0}, 0, 0);
        Speaker& k = c.speakers[0];
        t.requiredTimeslotTags = k.requiredTimeslotTags = {"TS"};
        t.preferredTimeslotTags = k.preferredTimeslotTags = {"TS"};
        t.prohibitedTimeslotTags = k.prohibitedTimeslotTags = {"X"};
        t.undesiredTimeslotTags = k.undesiredTimeslotTags = {"X"};
        t.requiredRoomTags = k.requiredRoomTags = {"RM"};
        t.preferredRoomTags = k.preferredRoomTags = {"RM"};
        t.prohibitedRoomTags = k.prohibitedRoomTags = {"X"};
        t.undesiredRoomTags = k.undesiredRoomTags = {"X"};
        checkRaw(c, {}, "the 16 tag constraints: 0 when every wish is met");
    }
    // One overlapping pair in different rooms: theme conflict 1 x 60, room change 1 x 120, theme
    // and audience 1 x 1 x 60.
    {
        ConferenceSchedule c = rawBase();
        for (int slot = 0; slot < 2; ++slot) {
            Talk& t = placeTalk(c, {slot}, slot, slot);
            t.themeTrackTags = {"AI"};
            t.audienceTypes = {"Dev"};
        }
        checkRaw(c,
                 {{"themeTrackConflictCost", 60.0},
                  {"themeTrackRoomChangeCost", 120.0},
                  {"audienceTypeThemeTrackConflictCost", 60.0}},
                 "theme conflict 60, room change 120, audience x theme 60");
        c.talks[1].themeTrackTags = {"Cloud"};
        checkRaw(c, {}, "the theme constraints: 0 on different themes");
    }
    {
        // Same theme, day and room, back to back.
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0).themeTrackTags = {"AI"};
        placeTalk(c, {1}, 3, 0).themeTrackTags = {"AI"};
        checkRaw(c, {}, "themeTrackRoomChangeCost: 0 in one room");
    }
    // 2 shared sectors x 30.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0).sectorTags = {"Fin", "Gov"};
        placeTalk(c, {1}, 2, 1).sectorTags = {"Fin", "Gov"};
        checkRaw(c, {{"sectorConflictCost", 60.0}}, "sectorConflictCost: 2 sectors x 30");
        c.talks[1].slotRoom = c.slotRoomOf(3, 1);
        checkRaw(c, {}, "sectorConflictCost: 0 without overlap");
    }
    // The level-1 talk (s3) ends after the level-2 talk (s0) starts: 60 + 60.
    {
        ConferenceSchedule c = rawBase();
        Talk& low = placeTalk(c, {0}, 3, 0);
        low.audienceLevel = 1;
        low.contentTags = {"CT"};
        Talk& high = placeTalk(c, {1}, 0, 1);
        high.audienceLevel = 2;
        high.contentTags = {"CT"};
        checkRaw(c, {{"contentAudienceLevelFlowViolationCost", 120.0}},
                 "contentAudienceLevelFlowViolationCost: combined 120");
        c.talks[0].slotRoom = c.slotRoomOf(0, 0);
        c.talks[1].slotRoom = c.slotRoomOf(3, 1);
        checkRaw(c, {}, "contentAudienceLevelFlowViolationCost: 0 in order");
    }
    // One shared content tag x 60, at equal levels.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0).contentTags = {"CT"};
        placeTalk(c, {1}, 1, 1).contentTags = {"CT"};
        checkRaw(c, {{"contentConflictCost", 60.0}}, "contentConflictCost: 60");
        c.talks[1].slotRoom = c.slotRoomOf(3, 1);
        checkRaw(c, {}, "contentConflictCost: 0 without overlap");
    }
    // Shared content and theme on days 0 and 1: (1 + 1) x 120.
    {
        ConferenceSchedule c = rawBase();
        for (int k = 0; k < 2; ++k) {
            Talk& t = placeTalk(c, {k}, k == 0 ? 0 : 4, k);
            t.contentTags = {"CT"};
            t.themeTrackTags = {"AI"};
        }
        checkRaw(c, {{"differentDayTalksCost", 240.0}}, "differentDayTalksCost: (1 + 1) x 120");
        c.talks[1].slotRoom = c.slotRoomOf(3, 0);  // same day, same room
        checkRaw(c, {}, "differentDayTalksCost: 0 on the same day");
    }
    // The talk with fewer favorites has the larger room (300 vs 100): 60 + 60.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 2).favoriteCount = 10;
        placeTalk(c, {1}, 3, 0).favoriteCount = 20;
        checkRaw(c, {{"popularTalksRoomSizeCost", 120.0}},
                 "popularTalksRoomSizeCost: combined 120");
        c.talks[0].slotRoom = c.slotRoomOf(0, 0);
        c.talks[1].slotRoom = c.slotRoomOf(3, 2);
        checkRaw(c, {}, "popularTalksRoomSizeCost: 0 when sizes follow");
    }
    // One speaker on days 0 and 2: (2 - 1) x 480.
    {
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0);
        placeTalk(c, {0}, 5, 1);
        checkRaw(c, {{"speakerMakespanCost", 480.0}}, "speakerMakespanCost: (2 - 1) x 480");
        c.talks[1].slotRoom = c.slotRoomOf(4, 1);  // days 0 and 1
        checkRaw(c, {}, "speakerMakespanCost: 0 within two days");
    }
    // The three rewards on one pair in one slot: a shared audience type, two levels, two languages.
    // Raw -60 each.
    {
        ConferenceSchedule c = rawBase();
        Talk& a = placeTalk(c, {0}, 0, 0);
        a.audienceTypes = {"Dev"};
        a.audienceLevel = 1;
        Talk& b = placeTalk(c, {1}, 0, 1);
        b.audienceTypes = {"Dev"};
        b.audienceLevel = 2;
        b.language = "de";
        checkRaw(c,
                 {{"audienceTypeDiversityCost", -60.0},
                  {"audienceLevelDiversityCost", -60.0},
                  {"languageDiversityCost", -60.0}},
                 "the 3 diversity rewards: raw -60 each");
        // One slot, but no shared audience type, one level, one language.
        c.talks[1].audienceTypes = {"Ops"};
        c.talks[1].audienceLevel = 1;
        c.talks[1].language = "en";
        checkRaw(c, {}, "the 3 diversity rewards: 0 when nothing is earned");
    }
    std::printf("\n");
}

// The default level and weight of each constraint. The rewards refuse hard() and any other level;
// every other constraint can change its level.
void verifyGuards() {
    std::printf("== (g) Catalog, reward and knob guards ==\n");
    const auto rows = defaultConstraints().info();
    const auto rowIs = [&](const char* name, optimaru::Level level, double weight,
                           bool reward = false) {
        const auto row = std::find_if(rows.begin(), rows.end(),
                                      [&](const auto& each) { return each.name == name; });
        check(row != rows.end() && row->default_level == level && row->default_weight == weight &&
                      row->level_flippable == !reward && row->reward == reward &&
                      row->default_enabled,
              std::string("info(): ") + name);
    };
    rowIs("talkTypeIncompatibilityCost", optimaru::Level::Hard, 100000.0);
    rowIs("roomUnavailabilityCost", optimaru::Level::Hard, 100000.0);
    rowIs("roomConflictCost", optimaru::Level::Hard, 1000.0);
    rowIs("speakerUnavailabilityCost", optimaru::Level::Hard, 100.0);
    rowIs("speakerConflictCost", optimaru::Level::Hard, 10.0);
    rowIs("talkPrerequisiteTalksCost", optimaru::Level::Hard, 10.0);
    rowIs("talkMutuallyExclusiveTalksTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("consecutiveTalksPauseCost", optimaru::Level::Hard, 1.0);
    rowIs("crowdControlRiskCost", optimaru::Level::Hard, 1.0);
    rowIs("speakerRequiredTimeslotTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("speakerProhibitedTimeslotTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("talkRequiredTimeslotTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("talkProhibitedTimeslotTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("speakerRequiredRoomTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("speakerProhibitedRoomTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("talkRequiredRoomTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("talkProhibitedRoomTagsCost", optimaru::Level::Hard, 1.0);
    rowIs("themeTrackConflictCost", optimaru::Level::Soft, 10.0);
    rowIs("themeTrackRoomChangeCost", optimaru::Level::Soft, 10.0);
    rowIs("sectorConflictCost", optimaru::Level::Soft, 10.0);
    rowIs("audienceTypeThemeTrackConflictCost", optimaru::Level::Soft, 1.0);
    rowIs("contentAudienceLevelFlowViolationCost", optimaru::Level::Soft, 10.0);
    rowIs("contentConflictCost", optimaru::Level::Soft, 100.0);
    rowIs("differentDayTalksCost", optimaru::Level::Soft, 10.0);
    rowIs("popularTalksRoomSizeCost", optimaru::Level::Soft, 10.0);
    rowIs("speakerPreferredTimeslotTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("speakerUndesiredTimeslotTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("talkPreferredTimeslotTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("talkUndesiredTimeslotTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("speakerPreferredRoomTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("speakerUndesiredRoomTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("talkPreferredRoomTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("talkUndesiredRoomTagsCost", optimaru::Level::Soft, 20.0);
    rowIs("speakerMakespanCost", optimaru::Level::Soft, 20.0);
    rowIs("audienceTypeDiversityCost", optimaru::Level::Soft, 1.0, true);
    rowIs("audienceLevelDiversityCost", optimaru::Level::Soft, 1.0, true);
    rowIs("languageDiversityCost", optimaru::Level::Soft, 10.0, true);
    const char* rewards[] = {"audienceTypeDiversityCost", "audienceLevelDiversityCost",
                             "languageDiversityCost"};
    bool rewardsRefuse = true;
    for (const char* name : rewards) {
        const std::string n = name;
        rewardsRefuse =
                rewardsRefuse && throwsInvalid([&] { defaultConstraints().hard(n); }) &&
                throwsInvalid([&] { defaultConstraints().level(n, optimaru::Level::Medium); }) &&
                !throwsInvalid([&] { defaultConstraints().soft(n); });
    }
    check(rewardsRefuse, "the 3 rewards refuse hard() and medium; soft() is a no-op");
    {
        LanguageDiversityCost component;
        check(component.reward && !component.level_flippable &&
                      throwsInvalid([&] { component.set_level(optimaru::Level::Hard); }),
              "a reward component refuses setLevel(Hard) itself");
    }
    bool othersFlip = true;
    for (const optimaru::ConstraintInfo& row : defaultConstraints().info()) {
        if (row.reward) continue;
        othersFlip = othersFlip && row.level_flippable &&
                     !throwsInvalid([&] { defaultConstraints().soft(row.name); }) &&
                     !throwsInvalid([&] { defaultConstraints().hard(row.name); });
    }
    check(othersFlip, "every other constraint flips both ways");
    {
        // A hard constraint moved to soft.
        ConferenceSchedule c = rawBase();
        placeTalk(c, {0}, 0, 0);
        placeTalk(c, {1}, 2, 0);  // roomConflictCost raw 30
        ScoreCalculator::prepare(c);
        DecomposedCalculator calculator;
        defaultConstraints().soft("roomConflictCost").into(calculator);
        const Score score = scoreWith(calculator, c);
        check(score.hard == 0 &&
                      std::fabs(score.soft + RoomConflictCost::kDefaultWeight * 30.0) < 1e-9,
              "soft(\"roomConflictCost\"): 30 raw -> soft at the default weight");
    }
    check(throwsInvalid([] { defaultConstraints().weight("roomConflictCost", -1.0); }) &&
                  throwsInvalid([] { defaultConstraints().exponent("roomConflictCost", 0.0); }),
          "a negative weight and a non-positive exponent are refused");
    check(throwsInvalid([] { defaultConstraints().weight("roomConflict", 2.0); }),
          "an unknown name is refused");
    std::printf("\n");
}

// A fresh copy of one default component. The Python bindings build repeats the same way.
ConstraintAssembly copyOf(const std::string& name) {
    ConstraintAssembly copy = defaultConstraints();
    copy.only({name});
    return copy;
}

// A (speaker 0, content C) at s0 r0 and B (speaker 1, content C) at s1 r0. Raw: roomConflictCost
// 60, contentConflictCost 60, all others 0.
ConferenceSchedule repeatInstance() {
    ConferenceSchedule c = rawBase();
    placeTalk(c, {0}, 0, 0).contentTags = {"C"};
    placeTalk(c, {1}, 1, 0).contentTags = {"C"};
    ScoreCalculator::prepare(c);
    return c;
}

ConstraintAssembly repeatedAssembly() {
    ConstraintAssembly assembly = defaultConstraints();
    assembly.offset("contentConflictCost", 30.0);
    assembly.add_instances(std::move(copyOf("contentConflictCost")
                                             .weight("contentConflictCost", 0.25)
                                             .exponent("contentConflictCost", 2.0)
                                             .offset("contentConflictCost", 120.0)
                                             .clip("contentConflictCost", false)));
    // An offset without clip is refused on hard, so that copy is soft; the hard copy is clipped.
    assembly.add_instances(std::move(copyOf("roomConflictCost")
                                             .soft("roomConflictCost")
                                             .weight("roomConflictCost", 2.0)
                                             .offset("roomConflictCost", 30.0)
                                             .clip("roomConflictCost", false)));
    assembly.add_instances(std::move(copyOf("roomConflictCost")
                                             .weight("roomConflictCost", 2.0)
                                             .offset("roomConflictCost", 30.0)));
    assembly.add_instances(
            std::move(copyOf("speakerConflictCost").offset("speakerConflictCost", -5.0)));
    assembly.add_instances(std::move(copyOf("languageDiversityCost")
                                             .weight("languageDiversityCost", 0.5)
                                             .offset("languageDiversityCost", 60.0)
                                             .clip("languageDiversityCost", false)));
    assembly.add_instances(std::move(copyOf("speakerMakespanCost")
                                             .offset("speakerMakespanCost", 100.0)
                                             .clip("speakerMakespanCost", false)));
    // Repeats on another level than their default, each with an offset.
    assembly.add_instances(std::move(copyOf("roomConflictCost")
                                             .soft("roomConflictCost")
                                             .weight("roomConflictCost", 3.0)
                                             .offset("roomConflictCost", 10.0)));
    assembly.add_instances(std::move(copyOf("themeTrackConflictCost")
                                             .hard("themeTrackConflictCost")
                                             .offset("themeTrackConflictCost", 5.0)));
    return assembly;
}

void verifyRepeatsAndOffsets() {
    std::printf("== (h) Repeated components, offset / clip ==\n");
    {
        ConferenceSchedule c = repeatInstance();
        ConstraintAssembly assembly = copyOf("contentConflictCost");
        assembly.add_instances(std::move(copyOf("contentConflictCost")
                                                 .weight("contentConflictCost", 0.5)
                                                 .exponent("contentConflictCost", 2.0)));
        DecomposedCalculator calculator;
        assembly.into(calculator);
        const Score score = scoreWith(calculator, c);
        check(score.hard == 0 && score.soft == -(100.0 * 60 + 0.5 * 60.0 * 60.0),
              "content x 100 + 0.5 x content^2: -(6000 + 1800) soft");
        const auto entries = calculator.constraint_costs();
        check(entries.size() == 2 && entries[0].unit_costs == entries[1].unit_costs &&
                      entries[0].unit_costs == std::vector<double>{60.0} &&
                      entries[1].weight == 0.5 && entries[1].exponent == 2.0 &&
                      entries[1].default_weight == 100.0,
              "two instances, the same raw total, each with its own knobs");
    }
    {
        ConferenceSchedule c = repeatInstance();
        // Only what lies beyond 20 counts: 60 - 20 = 40.
        DecomposedCalculator threshold;
        copyOf("contentConflictCost").offset("contentConflictCost", 20.0).into(threshold);
        check(scoreWith(threshold, c).soft == -100.0 * 40, "threshold offset 20: 100 x 40");
        // Without clip: 60 - 100 = -40, a reward.
        DecomposedCalculator literal;
        copyOf("contentConflictCost")
                .offset("contentConflictCost", 100.0)
                .clip("contentConflictCost", false)
                .into(literal);
        check(scoreWith(literal, c).soft == 100.0 * 40,
              "literal offset 100: 100 x (60 - 100), a reward");
        // A total of 0 stays 0 with clip and is charged without it.
        DecomposedCalculator zeroThreshold;
        copyOf("speakerMakespanCost").offset("speakerMakespanCost", -10.0).into(zeroThreshold);
        DecomposedCalculator zeroLiteral;
        copyOf("speakerMakespanCost")
                .offset("speakerMakespanCost", -10.0)
                .clip("speakerMakespanCost", false)
                .into(zeroLiteral);
        check(scoreWith(zeroThreshold, c).soft == 0.0 &&
                      scoreWith(zeroLiteral, c).soft == -20.0 * 10,
              "makespan total 0, offset -10: threshold 0, literal 20 x 10");
        // A negative threshold offset adds to a non-zero total.
        DecomposedCalculator negative;
        copyOf("contentConflictCost").offset("contentConflictCost", -10.0).into(negative);
        check(scoreWith(negative, c).soft == -100.0 * 70,
              "content threshold offset -10: 100 x (60 + 10)");
        // Hard rounds the one total: 3 x (60 - 59.5) = 1.5 -> 2.
        DecomposedCalculator hard;
        copyOf("roomConflictCost")
                .weight("roomConflictCost", 3.0)
                .offset("roomConflictCost", 59.5)
                .into(hard);
        check(scoreWith(hard, c).hard == -2,
              "room threshold offset 59.5 at weight 3: llround(1.5) = 2 hard");
        // Soft without clip: 1000 x (60 - 100) = -40000, and 3 x (60 - 59.5) = 1.5 is not rounded.
        DecomposedCalculator softReward;
        copyOf("roomConflictCost")
                .soft("roomConflictCost")
                .offset("roomConflictCost", 100.0)
                .clip("roomConflictCost", false)
                .into(softReward);
        DecomposedCalculator softHalf;
        copyOf("roomConflictCost")
                .soft("roomConflictCost")
                .weight("roomConflictCost", 3.0)
                .offset("roomConflictCost", 59.5)
                .clip("roomConflictCost", false)
                .into(softHalf);
        const Score reward = scoreWith(softReward, c);
        const Score half = scoreWith(softHalf, c);
        check(reward.hard == 0 && reward.soft == 40000.0 && half.hard == 0 && half.soft == -1.5,
              "room literal offsets on soft: +40000 (a reward below 100), "
              "-1.5 (not rounded)");
    }
    {
        // On hard, an offset without clip is refused at reset, whatever its sign and the order of
        // the setters: +100 would reward a schedule without room conflicts, -20 would charge one.
        auto resetRefusal = [](ConstraintAssembly assembly) {
            ConferenceSchedule c = repeatInstance();
            DecomposedCalculator calculator;
            assembly.into(calculator);
            try {
                scoreWith(calculator, c);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        auto refusal = [](const std::string& name) {
            return "Constraint '" + name +
                   "' cannot use clip=false with a non-zero offset on a level "
                   "that counts toward the hard score (hard 0 must mean no "
                   "violation)";
        };
        check(resetRefusal(copyOf("roomConflictCost")
                                   .offset("roomConflictCost", 100.0)
                                   .clip("roomConflictCost", false)) ==
                              refusal("roomConflictCost") &&
                      resetRefusal(copyOf("roomConflictCost")
                                           .clip("roomConflictCost", false)
                                           .offset("roomConflictCost", -20.0)) ==
                              refusal("roomConflictCost"),
              "room literal offset +100 / -20 on hard: refused at reset");
        check(resetRefusal(copyOf("contentConflictCost")
                                   .offset("contentConflictCost", 50.0)
                                   .clip("contentConflictCost", false)
                                   .hard("contentConflictCost")) == refusal("contentConflictCost"),
              "content literal offset moved to hard afterwards: refused at reset");
        ConstraintAssembly repeated = copyOf("roomConflictCost");
        repeated.add_instances(std::move(copyOf("roomConflictCost")
                                                 .offset("roomConflictCost", 100.0)
                                                 .clip("roomConflictCost", false)));
        check(resetRefusal(std::move(repeated)) == refusal("roomConflictCost"),
              "a literal hard repeat next to the default: refused at reset");
        check(resetRefusal(copyOf("roomConflictCost").offset("roomConflictCost", 100.0)).empty() &&
                      resetRefusal(copyOf("roomConflictCost").clip("roomConflictCost", false))
                              .empty() &&
                      resetRefusal(copyOf("roomConflictCost")
                                           .soft("roomConflictCost")
                                           .offset("roomConflictCost", 100.0)
                                           .clip("roomConflictCost", false))
                              .empty(),
              "room: a threshold offset or clip=false with offset 0 on hard, "
              "and the literal offset on soft, are allowed");
    }
    {
        // Random walk: incremental == a fresh calculator of the same assembly.
        ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 23);
        ScoreCalculator::prepare(c);
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        optimaru::Editor<ConferenceSchedule> editor(c, calculator);
        std::mt19937_64 rng(321);
        std::uniform_real_distribution<double> unit(0.0, 1.0);
        int mismatches = 0;
        const int steps = 400;
        for (int step = 0; step < steps; ++step) {
            const int talk = static_cast<int>(rng() % c.talkCount());
            const int value = unit(rng) < 0.1 ? -1 : static_cast<int>(rng() % c.slotRoomCount());
            editor.assign(talk, value);
            ConferenceSchedule shadow = c;
            DecomposedCalculator fresh;
            repeatedAssembly().into(fresh);
            const Score full = scoreWith(fresh, shadow);
            const Score incremental = editor.score();
            if (!optimaru::scores_agree(incremental, full)) {
                if (++mismatches <= 3) {
                    std::printf("  MISMATCH @step %d: incremental=%s full=%s\n", step,
                                incremental.str().c_str(), full.str().c_str());
                }
            }
        }
        check(mismatches == 0, std::to_string(steps) +
                                       " random moves with repeated, shifted components: "
                                       "incremental == fresh");
    }
    {
        ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 12, /*seed*/ 29);
        Solver::Config config;
        config.time_limit = std::chrono::seconds(2);
        config.step_limit = 5000;
        config.seed = 5;
        config.score_checks = optimaru::ScoreChecks::Full;
        config.ruin_recreate_unimproved_step_trigger = 200;
        config.ruin_recreate_polish_steps = 100;
        DecomposedCalculator calculator;
        repeatedAssembly().into(calculator);
        bool corrupted = false;
        try {
            Solver solver(config);
            solver.solve(c, calculator);
        } catch (const optimaru::ScoreMismatchError& e) {
            corrupted = true;
            std::printf("  ScoreMismatchError: %s\n", e.what());
        }
        check(!corrupted, "FULL_ASSERT solve with repeated, shifted components");
        DecomposedCalculator fresh;
        repeatedAssembly().into(fresh);
        check(!corrupted && sameScore(c.score, scoreWith(fresh, c)),
              "the reported score == a fresh recompute of the same assembly");
    }
    std::printf("\n");
}

}  // namespace

int main() {
    verifyAssemblyParity();
    verifyIncremental();
    verifyOverrides();
    verifyConstraintTotals();
    verifyFullAssertSolve();
    verifyRawCostsByHand();
    verifyGuards();
    verifyRepeatsAndOffsets();

    if (failures == 0) {
        std::printf("All conference-scheduling plugin checks PASSED.\n");
        return 0;
    }
    std::printf("%d conference-scheduling plugin check(s) FAILED.\n", failures);
    return 1;
}
