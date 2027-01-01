// Instances and checks shared by the C++ tests.
#ifndef MNT_TEST_FIXTURES_HPP
#define MNT_TEST_FIXTURES_HPP

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "mnt/model/domain.hpp"
#include "optimaru/testing/check.hpp"

namespace mnt_test {

using namespace mnt;

using optimaru::testing::check;
using optimaru::testing::failures;

inline void checkScore(const std::string& label, const Score& actual, long long expectedHard,
                       double expectedSoft) {
    const bool ok = (actual.hard == expectedHard && std::fabs(actual.soft - expectedSoft) < 1e-9);
    std::printf("  [%s] %-46s got=%s expected=%lldhard/%gsoft\n", ok ? "PASS" : "FAIL",
                label.c_str(), actual.str().c_str(), expectedHard, expectedSoft);
    if (!ok) ++failures;
}

// 2021-02-01 (a Monday) as an epoch day.
inline constexpr std::int64_t DAY_1 = 18659;

// A random instance for the incremental check and the solves.
inline MaintenanceSchedule buildRandomInstance(int jobCount, std::uint64_t seed) {
    MaintenanceSchedule s;
    s.fromDate = DAY_1;
    s.toDate = DAY_1 + 8 * 7;  // 8 weeks
    s.crews.push_back({"1", "Alpha crew"});
    s.crews.push_back({"2", "Beta crew"});
    s.crews.push_back({"3", "Gamma crew"});
    const std::vector<std::string> tagPool = {"Downtown", "Uptown", "Park", "Airport", "Subway"};
    std::mt19937_64 rng(seed);
    for (int i = 0; i < jobCount; ++i) {
        Job job;
        job.id = std::to_string(i);
        job.name = "Job " + std::to_string(i);
        job.durationInDays = static_cast<int>(rng() % 11);  // 0..10
        const std::int64_t anchor = s.fromDate + static_cast<std::int64_t>(rng() % 40);
        if (rng() % 4 != 0) job.minStartDate = anchor;
        if (rng() % 4 != 0) job.maxEndDate = anchor + 7 + static_cast<std::int64_t>(rng() % 14);
        if (rng() % 4 != 0) job.idealEndDate = anchor + 4 + static_cast<std::int64_t>(rng() % 9);
        const int tagCount = static_cast<int>(rng() % 3);  // 0..2 tags
        for (int t = 0; t < tagCount; ++t) job.tags.push_back(tagPool[rng() % tagPool.size()]);
        s.jobs.push_back(std::move(job));
    }
    return s;
}

}  // namespace mnt_test

#endif  // MNT_TEST_FIXTURES_HPP
