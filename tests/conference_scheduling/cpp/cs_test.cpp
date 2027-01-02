// Tests of the tallies and of the default solve; the constraints are in cs_plugin_test.cpp.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/score/constraint/common.hpp"
#include "cs/model/domain.hpp"
#include "cs/score/calculation/score_calculator.hpp"
#include "cs/score/calculation/tallies.hpp"
#include "cs/solver.hpp"
#include "cs_fixtures.hpp"
#include "cs_reference.hpp"

using namespace cs;
using namespace cs_test;

namespace {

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

// The totals that differ, by their position in Breakdown, which holds nothing but int64 members.
std::string breakdownDifference(const Breakdown& actual, const Breakdown& expected) {
    static_assert(std::is_trivially_copyable_v<Breakdown> &&
                  sizeof(Breakdown) % sizeof(std::int64_t) == 0);
    std::array<std::int64_t, sizeof(Breakdown) / sizeof(std::int64_t)> got, want;
    std::memcpy(got.data(), &actual, sizeof(Breakdown));
    std::memcpy(want.data(), &expected, sizeof(Breakdown));
    std::string differs;
    for (std::size_t i = 0; i < got.size(); ++i) {
        if (got[i] != want[i]) {
            differs += " member " + std::to_string(i) + ": " + std::to_string(got[i]) +
                       " != " + std::to_string(want[i]);
        }
    }
    return differs;
}

// Random walk of joins and leaves: every total == the reference's, and the hot talks == those of
// fresh tallies. The weighted score would miss two swapped totals of equal weight.
void verifyTallies() {
    std::printf("== (a) Every total of the tallies == the reference ==\n");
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
    int hotMismatches = 0;
    const int steps = 2000;
    for (int step = 0; step < steps; ++step) {
        if (unit(rng) < 0.75) {
            // A tenth of the moves unassign the talk.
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
        const std::string differs = breakdownDifference(tallies.breakdown(), reference::count(c));
        if (!differs.empty() && ++mismatches <= 3) {
            std::printf("  MISMATCH @step %d:%s\n", step, differs.c_str());
        }
        ConferenceTallies fresh;
        fresh.reset(c);
        for (int i = 0; i < talkCount; ++i)
            hotMismatches += tallies.isHotTalk(i) != fresh.isHotTalk(i) ? 1 : 0;
    }
    check(mismatches == 0, std::to_string(steps) + " random moves, every total == the reference");
    check(hotMismatches == 0, "the hot talks == fresh tallies");

    // A leave counts only while the talk still holds that value, so a join heard first gives the
    // same result.
    BreakdownProjection projection;
    projection.reset_once(c);
    int talk = 0;
    while (talk < talkCount && c.talks[talk].slotRoom < 0) ++talk;
    check(talk < talkCount, "the walk leaves a talk assigned");
    if (talk < talkCount) {
        const int from = c.talks[talk].slotRoom;
        const int to = (from + 1) % valueCount;
        projection.on_member_changed(to, talk, /*joined*/ true);
        projection.on_member_changed(from, talk, /*joined*/ false);
        c.talks[talk].slotRoom = to;
        check(breakdownDifference(projection.breakdown(), reference::count(c)).empty(),
              "a join heard before the leave of the same move");
    }
    std::printf("\n");
}

// The engine checks every move's incremental score against a full recompute and throws
// ScoreMismatchError when they differ.
void verifyFullAssertSolve() {
    std::printf("== (b) FULL_ASSERT solve ==\n");
    ConferenceSchedule c = buildRandomInstance(/*talkCount*/ 18, /*seed*/ 11);

    Solver::Config config;
    // No step limit: the solver searches in segments only when nothing but the time ends the solve.
    config.time_limit = std::chrono::milliseconds(500);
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
        std::printf("  ScoreMismatchError: %s\n", e.what());
    }
    check(!corrupted, "FULL_ASSERT solve without score corruption");
    if (!corrupted) {
        const Score recomputed = ScoreCalculator::score(c);
        check(final.hard == recomputed.hard && std::fabs(final.soft - recomputed.soft) < 1e-9,
              "solver-reported score == full recompute");
    }
    std::printf("\n");
}

// Pinned talks keep their place, and an easy instance reaches hard 0 with every talk assigned.
void verifyPinnedSolve() {
    std::printf("== (c) Pinned talk survives a solve ==\n");
    ConferenceSchedule c = makeBase();
    // Nine talks of four speakers in 6 slots x 3 rooms.
    for (int i = 0; i < 9; ++i) addTalk(c, ("P" + std::to_string(i)).c_str(), {i % 4});
    const int pinnedValue = c.slotRoomOf(/*slot*/ 3, /*room*/ 2);
    c.talks[0].slotRoom = pinnedValue;
    c.talks[0].pinned = true;

    Solver::Config config;
    config.time_limit = std::chrono::seconds(1);
    config.step_limit = 20000;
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
    verifyTallies();
    verifyFullAssertSolve();
    verifyPinnedSolve();

    if (failures == 0) {
        std::printf("All conference-scheduling checks PASSED.\n");
        return 0;
    }
    std::printf("%d conference-scheduling check(s) FAILED.\n", failures);
    return 1;
}
