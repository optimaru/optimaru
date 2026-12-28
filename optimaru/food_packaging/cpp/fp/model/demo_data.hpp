#ifndef FP_DEMO_DATA_HPP
#define FP_DEMO_DATA_HPP

#include "fp/model/domain.hpp"

namespace fp {

// The demo plant (5 lines, 100 jobs), drawn with a fixed seed (37): the same instance on every
// platform. Minute 0 is a Monday; a job's ideal end is 16:00 of some day.
PackagingSchedule generateDemoData(int lineCount = 5, int jobCount = 100);

}  // namespace fp

#endif  // FP_DEMO_DATA_HPP
