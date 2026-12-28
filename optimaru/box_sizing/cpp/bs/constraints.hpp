#ifndef BS_CONSTRAINTS_HPP
#define BS_CONSTRAINTS_HPP

// All constraint components. Each has its own file under score/constraint/, named after its struct;
// what they share is in common.hpp. To add one: a file, an include here and, for the default set, a
// line in defaultConstraints() below.

#include "bs/score/constraint/board_area_cost.hpp"
#include "bs/score/constraint/box_cost.hpp"
#include "bs/score/constraint/box_type_cost.hpp"
#include "bs/score/constraint/box_type_limit_cost.hpp"
#include "bs/score/constraint/box_weight_cost.hpp"
#include "bs/score/constraint/common.hpp"
#include "bs/score/constraint/parcel_fit_cost.hpp"
#include "bs/score/constraint/shipping_cost.hpp"
#include "bs/score/constraint/void_volume_cost.hpp"

namespace bs {

// The default constraints, each with its own defaults, the unit constraints before the globals.
// constraint_info() reads the catalog off this assembly. Change single ones by name:
//
//     DecomposedCalculator calc;
//     defaultConstraints()
//         .weight("boxTypeCost", 50000)
//         .drop("boxCost")
//         .into(calc);
inline ConstraintAssembly defaultConstraints() {
    ConstraintAssembly assembly;
    assembly.emplace<ParcelFitCost>();
    assembly.emplace<BoxWeightCost>();
    assembly.emplace<VoidVolumeCost>();
    assembly.emplace<BoxCost>();
    assembly.emplace<BoardAreaCost>();
    assembly.emplace<ShippingCost>();
    assembly.emplace<BoxTypeLimitCost>();
    assembly.emplace<BoxTypeCost>();
    return assembly;
}

inline void addDefaultConstraints(DecomposedCalculator& calculator) {
    defaultConstraints().into(calculator);
}

}  // namespace bs

#endif  // BS_CONSTRAINTS_HPP
