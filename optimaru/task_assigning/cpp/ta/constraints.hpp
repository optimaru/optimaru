#ifndef TA_CONSTRAINTS_HPP
#define TA_CONSTRAINTS_HPP

// The default constraints: one component per *_cost.hpp below score/constraint/, in the order of
// the file names. To add one, add a file: scripts/catalog.py writes the list at every build. What
// the components share is in common.hpp.

#include <cstdint>

#include "ta/catalog/constraints.hpp"
#include "ta/score/constraint/common.hpp"

namespace ta {

// The default constraints, each with its own defaults. constraint_info() reads the catalog off this
// assembly, which lists the global unassignedTasksCost last. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("criticalPriorityTaskEndTimeCost", 2)
//         .drop("majorPriorityTaskEndTimeCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    return optimaru::default_assembly_of<ConstraintAssembly, CatalogConstraints>();
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

// The default weight of a priority's end times (4 / 2 / 1), for the full recompute.
inline std::int64_t priorityWeight(Priority priority) {
    constexpr auto kCritical =
            static_cast<std::int64_t>(CriticalPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMajor = static_cast<std::int64_t>(MajorPriorityTaskEndTimeCost::kDefaultWeight);
    constexpr auto kMinor = static_cast<std::int64_t>(MinorPriorityTaskEndTimeCost::kDefaultWeight);
    static_assert(kCritical == CriticalPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMajor == MajorPriorityTaskEndTimeCost::kDefaultWeight &&
                          kMinor == MinorPriorityTaskEndTimeCost::kDefaultWeight,
                  "the full recompute assumes integral priority weights");
    switch (priority) {
        case Priority::CRITICAL:
            return kCritical;
        case Priority::MAJOR:
            return kMajor;
        case Priority::MINOR:
        default:
            return kMinor;
    }
}

}  // namespace ta

#endif  // TA_CONSTRAINTS_HPP
