// Instances and checks shared by the C++ tests.
#ifndef CS_TEST_FIXTURES_HPP
#define CS_TEST_FIXTURES_HPP

#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "cs/constraints.hpp"
#include "cs/model/domain.hpp"
#include "cs/solver.hpp"
#include "optimaru/testing/check.hpp"

namespace cs_test {

using namespace cs;

using optimaru::testing::check;
using optimaru::testing::failures;

// A random instance that touches every constraint.
inline ConferenceSchedule buildRandomInstance(int talkCount, std::uint64_t seed) {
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

// Every constraint, one that is off by default at weight 1 so that a wrong delta shows.
inline ConstraintAssembly everyConstraint() {
    ConstraintAssembly assembly = defaultConstraints();
    for (const auto& row : defaultConstraints().info())
        if (!row.default_enabled) assembly.weight(row.name, 1.0);
    return assembly;
}

// Every move of move/custom/, one that is off by default too.
inline void turnOnEveryMove(Solver::Config& config) {
    CatalogMoves::for_each(
            [&](auto tag) { config.own_moves.template on<typename decltype(tag)::type>() = true; });
}

}  // namespace cs_test

#endif  // CS_TEST_FIXTURES_HPP
