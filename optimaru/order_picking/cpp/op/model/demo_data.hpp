#ifndef OP_DEMO_DATA_HPP
#define OP_DEMO_DATA_HPP

#include <cstdint>

#include "op/model/domain.hpp"

namespace op {

// The demo warehouse: 37 products (volumes in cm3), 8 orders, by default 5 trolleys of 4 buckets of
// 60*40*20 cm3, starting at (A,1) LEFT row 0. A seed gives the same instance on every platform.
//
// Throws std::invalid_argument when bucketCapacity is smaller than the largest product: every
// product must fit in one bucket.
OrderPickingSolution buildDemoData(int trolleysCount = 5, int bucketCount = 4,
                                   int bucketCapacity = 60 * 40 * 20, int ordersCount = 8,
                                   std::int64_t seed = 37);

// The largest product volume in the demo catalog.
int demoMaxProductSize();

}  // namespace op

#endif  // OP_DEMO_DATA_HPP
