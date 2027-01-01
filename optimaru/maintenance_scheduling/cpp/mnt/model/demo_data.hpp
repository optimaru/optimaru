#ifndef MNT_DEMO_DATA_HPP
#define MNT_DEMO_DATA_HPP

#include <cstdint>
#include <string>

#include "mnt/model/domain.hpp"

namespace mnt {

// The demo instances, drawn from a fixed seed (17), the same on every platform.
//   SMALL: 3 crews, 8 weeks, 14 jobs   LARGE: 5 crews, 16 weeks, 48 jobs
enum class DemoData { SMALL, LARGE };

// `fromDate` is the first day of the calendar, a Monday.
MaintenanceSchedule generateDemoData(DemoData demoData, std::int64_t fromDate);

// ISO yyyy-mm-dd.
std::string formatDate(std::int64_t epochDay);

}  // namespace mnt

#endif  // MNT_DEMO_DATA_HPP
