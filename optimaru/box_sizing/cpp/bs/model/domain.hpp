#ifndef BS_DOMAIN_HPP
#define BS_DOMAIN_HPP

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace bs {

// The engine's own score, without a medium level. Volumes are whole numbers and soft is a double,
// so ScoreCalculator::prepare refuses a problem whose shipped volume could pass 2^53. The board
// area (up to six times the volume) has no such bound: beyond 2^53 it is summed to a double's
// precision.
using Score = optimaru::Score;

// The three sides of a size, ascending: a parcel may be turned any way.
using Sides = std::array<std::int64_t, 3>;

inline Sides sortedSides(std::int64_t length, std::int64_t width, std::int64_t height) {
    Sides sides{length, width, height};
    std::sort(sides.begin(), sides.end());
    return sides;
}

// One candidate box size. Lengths and weights are whole numbers in the caller's unit.
struct Box {
    std::string id;
    std::int64_t length = 0;  // inner size, > 0
    std::int64_t width = 0;
    std::int64_t height = 0;
    std::optional<std::int64_t> maxWeight;  // no limit when empty
    double cost = 0.0;                      // of one box of this size (material, freight), >= 0
    // Already stocked and staying: in use even without a parcel.
    bool required = false;
    // The dimensional-weight divisor, >= 1: a parcel in this box bills at least ceil(box volume /
    // dimDivisor). Empty = no dimensional weight.
    std::optional<std::int64_t> dimDivisor;
};

// What one shipment costs to ship: the price of the first break whose maxWeight is at least the
// billed weight. One table per zone; the one without a zone prices the parcels without one.
struct RateBreak {
    std::int64_t maxWeight = 0;  // >= 0, ascending within a table
    double price = 0.0;          // >= 0
};

struct RateTable {
    std::optional<std::string> zone;  // empty = the parcels without a zone
    std::vector<RateBreak> breaks;    // at least one, maxWeight strictly ascending

    // The price of a billed weight. Above all breaks it is the last price; only an assignment that
    // breaks a hard constraint gets there, because prepare refuses the others.
    double priceOf(std::int64_t billed) const {
        for (const RateBreak& rateBreak : breaks) {
            if (billed <= rateBreak.maxWeight) return rateBreak.price;
        }
        return breaks.empty() ? 0.0 : breaks.back().price;
    }
    // The position of the break that prices a billed weight; breaks.size()
    // above them all.
    std::size_t breakOf(std::int64_t billed) const {
        std::size_t index = 0;
        while (index < breaks.size() && billed > breaks[index].maxWeight) ++index;
        return index;
    }
};

// ceil(volume / dimDivisor), 0 without a divisor.
inline std::int64_t dimWeightOf(const Box& box) {
    if (!box.dimDivisor || *box.dimDivisor < 1) return 0;
    const std::int64_t volume = box.length * box.width * box.height;
    return volume / *box.dimDivisor + (volume % *box.dimDivisor != 0 ? 1 : 0);
}

// 2 (lw + lh + wh), the outside of the six faces.
inline std::int64_t boardAreaOf(const Box& box) {
    return 2 * (box.length * box.width + box.length * box.height + box.width * box.height);
}

// The packed content of one shipment, by its bounding size. `quantity` is how many shipments had
// this size; they all go in the same box. `box` is the decision variable: an index into
// BoxSizingProblem::boxes (-1 = unassigned).
struct Parcel {
    std::string id;
    std::int64_t length = 0;  // > 0
    std::int64_t width = 0;
    std::int64_t height = 0;
    std::int64_t weight = 0;    // >= 0, of one shipment
    std::int64_t quantity = 1;  // >= 1
    // The zone of its rate table; empty = the table without a zone.
    std::optional<std::string> zone;

    int box = -1;  // decision variable; -1 == unassigned

    bool isAssigned() const { return box >= 0; }
};

// The problem and its solution.
struct BoxSizingProblem {
    std::vector<Box> boxes;
    std::vector<Parcel> parcels;
    // How many distinct boxes may be in use, the required ones included; empty = no limit.
    std::optional<int> maxBoxTypes;
    // Shipping prices per zone; none = shippingCost is 0.
    std::vector<RateTable> rateTables;

    // True: the next solve starts from the parcels' boxes and places those at -1. False: a solve
    // ignores them. A solve resets it to false.
    bool warmStart = false;

    Score score;

    // Set by ScoreCalculator::prepare; whoever replaces boxes or parcels clears it.
    bool prepared = false;
    // Filled by ScoreCalculator::prepare.
    std::vector<Sides> boxSides;  // ascending
    std::vector<Sides> parcelSides;
    std::vector<std::int64_t> boxVolume;
    std::vector<std::int64_t> parcelVolume;
    std::vector<std::int64_t> boxArea;       // boardAreaOf
    std::vector<std::int64_t> boxDimWeight;  // dimWeightOf
    std::vector<int> parcelTable;            // index into rateTables; -1 without tables

    int boxCount() const { return static_cast<int>(boxes.size()); }
    int parcelCount() const { return static_cast<int>(parcels.size()); }

    // The terms of the score per (parcel, box). They need prepare().

    // The length by which the parcel exceeds the box, summed over the sorted sides; 0 = it fits in
    // some rotation.
    std::int64_t fitExcess(int parcel, int box) const {
        const Sides& p = parcelSides[parcel];
        const Sides& b = boxSides[box];
        return std::max<std::int64_t>(0, p[0] - b[0]) + std::max<std::int64_t>(0, p[1] - b[1]) +
               std::max<std::int64_t>(0, p[2] - b[2]);
    }
    // The parcel's weight above the box's maxWeight; 0 without a limit.
    std::int64_t weightExcess(int parcel, int box) const {
        const std::optional<std::int64_t>& limit = boxes[box].maxWeight;
        if (!limit) return 0;
        return std::max<std::int64_t>(0, parcels[parcel].weight - *limit);
    }
    // By size and by weight.
    bool fits(int parcel, int box) const {
        return fitExcess(parcel, box) == 0 && weightExcess(parcel, box) == 0;
    }
    // quantity * (box volume - parcel volume). A parcel larger than the box counts 0, so the cost
    // is never a bonus.
    std::int64_t voidOf(int parcel, int box) const {
        const std::int64_t air = boxVolume[box] - parcelVolume[parcel];
        return air > 0 ? parcels[parcel].quantity * air : 0;
    }

    // The parcel's own weight, or the box's dimensional weight when that is more.
    std::int64_t billedWeight(int parcel, int box) const {
        return std::max(parcels[parcel].weight, boxDimWeight[box]);
    }
    // The price of one shipment; 0 without rate tables.
    double shippingPrice(int parcel, int box) const {
        const int table = parcelTable[parcel];
        return table < 0 ? 0.0 : rateTables[table].priceOf(billedWeight(parcel, box));
    }

    // The rate table of a zone (empty = the one without a zone); -1 when there is none.
    int tableOf(const std::optional<std::string>& zone) const {
        for (std::size_t t = 0; t < rateTables.size(); ++t) {
            if (rateTables[t].zone == zone) return static_cast<int>(t);
        }
        return -1;
    }

    // Summary getters. They work without prepare(), and can overflow on values that prepare()
    // refuses.

    // Shipments per box.
    std::vector<std::int64_t> parcelsPerBox() const {
        std::vector<std::int64_t> counts(boxes.size(), 0);
        for (const Parcel& parcel : parcels) {
            if (parcel.box >= 0 && parcel.box < boxCount()) counts[parcel.box] += parcel.quantity;
        }
        return counts;
    }

    // Distinct boxes in use: those a parcel ships in and the required ones.
    int boxTypesUsed() const {
        std::vector<char> used(boxes.size(), 0);
        for (std::size_t b = 0; b < boxes.size(); ++b) used[b] = boxes[b].required ? 1 : 0;
        for (const Parcel& parcel : parcels) {
            if (parcel.box >= 0 && parcel.box < boxCount()) used[parcel.box] = 1;
        }
        int count = 0;
        for (char u : used) count += u;
        return count;
    }

    // quantity * (box volume - parcel volume) over the assigned parcels; a parcel larger than its
    // box counts 0.
    std::int64_t voidVolume() const {
        std::int64_t total = 0;
        for (const Parcel& parcel : parcels) {
            if (parcel.box < 0 || parcel.box >= boxCount()) continue;
            const Box& box = boxes[parcel.box];
            const std::int64_t air = box.length * box.width * box.height -
                                     parcel.length * parcel.width * parcel.height;
            if (air > 0) total += parcel.quantity * air;
        }
        return total;
    }

    // Shipped parcel volume / shipped box volume over the assigned parcels; 0 when nothing is
    // assigned. A parcel larger than its box counts as the box's volume, so the ratio is at most 1
    // and voidVolume() is the shipped box volume times (1 - fillRatio()).
    double fillRatio() const {
        long double parcelVolumeSum = 0.0L;
        long double boxVolumeSum = 0.0L;
        for (const Parcel& parcel : parcels) {
            if (parcel.box < 0 || parcel.box >= boxCount()) continue;
            const Box& box = boxes[parcel.box];
            const auto quantity = static_cast<long double>(parcel.quantity);
            const long double parcelVolume = static_cast<long double>(parcel.length) *
                                             static_cast<long double>(parcel.width) *
                                             static_cast<long double>(parcel.height);
            const long double boxVolume = static_cast<long double>(box.length) *
                                          static_cast<long double>(box.width) *
                                          static_cast<long double>(box.height);
            parcelVolumeSum += quantity * std::min(parcelVolume, boxVolume);
            boxVolumeSum += quantity * boxVolume;
        }
        return boxVolumeSum > 0.0L ? static_cast<double>(parcelVolumeSum / boxVolumeSum) : 0.0;
    }

    // quantity * the box's board over the assigned parcels.
    std::int64_t boardArea() const {
        std::int64_t total = 0;
        for (const Parcel& parcel : parcels) {
            if (parcel.box < 0 || parcel.box >= boxCount()) continue;
            total += parcel.quantity * boardAreaOf(boxes[parcel.box]);
        }
        return total;
    }

    // Per box, quantity * billed weight over its parcels.
    std::vector<std::int64_t> billedWeightPerBox() const {
        std::vector<std::int64_t> totals(boxes.size(), 0);
        for (const Parcel& parcel : parcels) {
            if (parcel.box < 0 || parcel.box >= boxCount()) continue;
            totals[parcel.box] +=
                    parcel.quantity * std::max(parcel.weight, dimWeightOf(boxes[parcel.box]));
        }
        return totals;
    }

    // Per box, quantity * shipping price over its parcels; a parcel whose zone has no table counts
    // 0.
    std::vector<double> shippingCostPerBox() const {
        std::vector<double> totals(boxes.size(), 0.0);
        for (const Parcel& parcel : parcels) {
            if (parcel.box < 0 || parcel.box >= boxCount()) continue;
            const int table = tableOf(parcel.zone);
            if (table < 0) continue;
            const std::int64_t billed = std::max(parcel.weight, dimWeightOf(boxes[parcel.box]));
            totals[parcel.box] +=
                    static_cast<double>(parcel.quantity) * rateTables[table].priceOf(billed);
        }
        return totals;
    }

    std::vector<int> assignment() const {
        std::vector<int> out;
        out.reserve(parcels.size());
        for (const Parcel& parcel : parcels) out.push_back(parcel.box);
        return out;
    }
};

}  // namespace bs

// Entities are parcels, the variable is Parcel::box, the values are the candidate boxes.
template <>
struct optimaru::SolutionTraits<bs::BoxSizingProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const bs::BoxSizingProblem& problem) { return problem.parcelCount(); }
    static int value_count(const bs::BoxSizingProblem& problem) { return problem.boxCount(); }
    static int value_of(const bs::BoxSizingProblem& problem, int parcel) {
        return problem.parcels[parcel].box;
    }
    static void assign(bs::BoxSizingProblem& problem, int parcel, int box) {
        problem.parcels[parcel].box = box;
    }
};

#endif  // BS_DOMAIN_HPP
