#ifndef CL_DEMO_DATA_HPP
#define CL_DEMO_DATA_HPP

#include <cstdint>

#include "cl/model/domain.hpp"

namespace cl {

// The demo: boxes of six kinds (mm and g; one kind fragile, it carries 5 kg) for pallets of 1200 x
// 800 x 1500 mm that carry 600 kg, for three stores in turn (the groups "store-1" to "store-3"). A
// seed gives the same instance on every platform. Throws std::invalid_argument for a negative
// count.
ContainerLoadingProblem generateDemoData(int itemCount = 40, int containerCount = 4,
                                         std::int64_t seed = 37);

}  // namespace cl

#endif  // CL_DEMO_DATA_HPP
