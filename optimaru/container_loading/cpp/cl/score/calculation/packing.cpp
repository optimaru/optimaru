#include "cl/score/calculation/packing.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

namespace cl {

namespace {

// (x, z, y): from the closed end towards the door, then up, then across.
bool before(const Point& a, const Point& b) {
    if (a.x != b.x) return a.x < b.x;
    if (a.z != b.z) return a.z < b.z;
    return a.y < b.y;
}

// The length two ranges [a, a + la) and [b, b + lb) share.
int shared(int a, int la, int b, int lb) {
    const int low = std::max(a, b);
    const int high = std::min(a + la, b + lb);
    return high > low ? high - low : 0;
}

// Whether an item that leaves later, at (lx, ly, lz), is in the way of one that leaves earlier, at
// (ex, ey, ez): 0 = no, 1 = between it and the door (and not wholly within problem.reachLength of
// its door-side face), 2 = on top of it (and not lifted off by hand).
int inTheWay(const ContainerLoadingProblem& problem, int ex, int ey, int ez, int el, int ew, int eh,
             int lx, int ly, int lz, int ll, int lw, int lh, bool laterByHand) {
    if (shared(ey, ew, ly, lw) == 0) return 0;
    if (lx >= ex + el) {
        if (shared(ez, eh, lz, lh) == 0) return 0;
        return problem.reachLength > 0 && lx + ll <= ex + el + problem.reachLength ? 0 : 1;
    }
    if (lz >= ez + eh && shared(ex, el, lx, ll) > 0) return laterByHand ? 0 : 2;
    return 0;
}

int inTheWay(const ContainerLoadingProblem& problem, const Box& earlier, const Box& later) {
    return inTheWay(problem, earlier.x, earlier.y, earlier.z, earlier.length, earlier.width,
                    earlier.height, later.x, later.y, later.z, later.length, later.width,
                    later.height, later.byHand);
}

// Whether `item`, `length` long at x, reaches outside its stop's zone; false without a zone.
bool outsideZone(const ContainerLoadingProblem& problem, int container, int item, int x,
                 int length) {
    int low = 0;
    int high = 0;
    return problem.anyStopZone && problem.zoneRange(container, item, low, high) &&
           (x < low || x + length > high);
}

// How far a load may exceed what an item carries before it counts: the shares are rounded. The
// decoder and stackingExcess must agree on it.
double loadTolerance(double load, double carried) {
    return std::max(1e-6, 1e-12 * std::max(load, carried));
}

bool over(double load, double carried) { return load - carried > loadTolerance(load, carried); }

// Passes `weight`, resting on `supports`, down to the boxes that carry a limit or stand on one that
// does. `added` gets (box, load added), highest index first: a box's supports have lower indices,
// so a box has received everything before it passes it on.
void passDown(const Packing& packing, const std::vector<std::pair<int, double>>& supports,
              double weight, std::vector<std::pair<int, double>>& added) {
    added.clear();
    const auto add = [&added](std::size_t from, int box, double load) {
        std::size_t at = from;
        while (at < added.size() && added[at].first > box) ++at;
        if (at < added.size() && added[at].first == box) {
            added[at].second += load;
        } else {
            added.insert(added.begin() + static_cast<std::ptrdiff_t>(at), {box, load});
        }
    };
    for (const auto& [box, share] : supports) {
        if (packing.bearsLimit[static_cast<std::size_t>(box)]) add(0, box, weight * share);
    }
    for (std::size_t next = 0; next < added.size(); ++next) {
        const auto [box, load] = added[next];
        for (int s = packing.supportStart[static_cast<std::size_t>(box)];
             s < packing.supportStart[static_cast<std::size_t>(box) + 1]; ++s) {
            const int below = packing.supportBox[static_cast<std::size_t>(s)];
            if (packing.bearsLimit[static_cast<std::size_t>(below)])
                add(next + 1, below, load * packing.supportShare[static_cast<std::size_t>(s)]);
        }
    }
}

// Adds the weight of the box just placed (or replayed) to the loads of the boxes under it. Always
// in the order of placement, so a decode resumed from a prefix has exactly the loads of one from
// scratch.
void addLoad(const ContainerLoadingProblem& problem, Packing& packing, std::size_t index,
             std::vector<std::pair<int, double>>& supports,
             std::vector<std::pair<int, double>>& added) {
    const double weight = static_cast<double>(
            problem.items[static_cast<std::size_t>(packing.boxes[index].item)].weight);
    if (weight <= 0.0) return;
    supports.clear();
    bool reachesLimit = false;
    for (int s = packing.supportStart[index]; s < packing.supportStart[index + 1]; ++s) {
        const int below = packing.supportBox[static_cast<std::size_t>(s)];
        supports.emplace_back(below, packing.supportShare[static_cast<std::size_t>(s)]);
        reachesLimit = reachesLimit || packing.bearsLimit[static_cast<std::size_t>(below)];
    }
    if (!reachesLimit) return;
    passDown(packing, supports, weight, added);
    for (const auto& [box, load] : added) packing.carried[static_cast<std::size_t>(box)] += load;
}

// Packing::above again, last box first: a box's supports have lower indices.
void recomputeAbove(Packing& packing) {
    const std::size_t count = packing.boxes.size();
    packing.above.assign(count, 0);
    for (std::size_t b = count; b-- > 0;) {
        for (int s = packing.supportStart[b]; s < packing.supportStart[b + 1]; ++s) {
            int& below = packing.above[static_cast<std::size_t>(
                    packing.supportBox[static_cast<std::size_t>(s)])];
            below = std::max(below, packing.above[b] + 1);
        }
    }
}

// Drops everything the decode did from list position `keep` on.
void truncate(const ContainerLoadingProblem& problem, Packing& packing, int keep) {
    std::size_t kept = packing.boxes.size();
    while (kept > 0 && packing.boxes[kept - 1].position >= keep) --kept;
    for (std::vector<int>& cell : packing.cells) {
        while (!cell.empty() && cell.back() >= static_cast<int>(kept)) cell.pop_back();
    }
    packing.tops.erase(std::remove_if(packing.tops.begin(), packing.tops.end(),
                                      [kept](const std::pair<int, int>& top) {
                                          return top.second >= static_cast<int>(kept);
                                      }),
                       packing.tops.end());
    auto& points = packing.points;
    points.erase(std::remove_if(points.begin(), points.end(),
                                [keep](const Point& point) { return point.born >= keep; }),
                 points.end());
    // A point that is free again, or whose ray a removed box stopped, is measured anew.
    for (Point& point : points) {
        bool stale = false;
        if (point.died != Point::kOpen) {
            if (point.died < keep) continue;
            point.died = Point::kOpen;
            stale = true;
        }
        if (point.room[0] < 0) continue;  // not measured yet
        // The removed boxes (in `boxes` past `kept`) may have stopped the rays of points that stay.
        for (std::size_t r = kept; r < packing.boxes.size() && !stale; ++r) {
            const Box& box = packing.boxes[r];
            const bool inX = box.x <= point.x && point.x < box.x + box.length;
            const bool inY = box.y <= point.y && point.y < box.y + box.width;
            const bool inZ = box.z <= point.z && point.z < box.z + box.height;
            stale = (inY && inZ && box.x >= point.x && point.room[0] == box.x - point.x) ||
                    (inX && inZ && box.y >= point.y && point.room[1] == box.y - point.y) ||
                    (inX && inY && box.z >= point.z && point.room[2] == box.z - point.z);
        }
        if (stale) point.room[0] = -1;
    }
    const bool removed = kept < packing.boxes.size();
    packing.boxes.resize(kept);
    if (problem.trackSupports() && removed) {
        packing.supportStart.resize(packing.boxes.size() + 1);
        packing.supportBox.resize(static_cast<std::size_t>(packing.supportStart.back()));
        packing.supportShare.resize(static_cast<std::size_t>(packing.supportStart.back()));
    }
    if (problem.anyLoadLimit && removed) {
        packing.bearsLimit.resize(kept);
        // The loads again, in the order of placement.
        packing.carried.assign(kept, 0.0);
        std::vector<std::pair<int, double>> supports;
        std::vector<std::pair<int, double>> added;
        for (std::size_t b = 0; b < kept; ++b) addLoad(problem, packing, b, supports, added);
    }
    if (problem.anyLayerLimit) {
        packing.level.resize(kept);
        recomputeAbove(packing);
    }
}

// The most cells a container's length is cut into (Packing::cells).
constexpr int kCells = 32;

int cellOf(const Packing& packing, int x) {
    return std::min(static_cast<int>(packing.cells.size()) - 1, x / packing.cellLength);
}

// Calls visit(box) for every box whose x-range may meet [low, high) (high > low), possibly more
// than once. Stops and returns true when visit does.
template <typename Visit>
bool anyInRange(const Packing& packing, int low, int high, Visit&& visit) {
    const int first = cellOf(packing, std::max(0, low));
    const int last = cellOf(packing, std::max(0, high - 1));
    for (int c = first; c <= last; ++c) {
        for (int index : packing.cells[static_cast<std::size_t>(c)]) {
            if (visit(packing.boxes[static_cast<std::size_t>(index)])) return true;
        }
    }
    return false;
}

// Calls visit(index, box) for every box whose top is at height z, in index order. Stops when visit
// returns true.
template <typename Visit>
void eachTopAt(const Packing& packing, int z, Visit&& visit) {
    auto at = std::lower_bound(packing.tops.begin(), packing.tops.end(), std::make_pair(z, -1));
    for (; at != packing.tops.end() && at->first == z; ++at) {
        if (visit(at->second, packing.boxes[static_cast<std::size_t>(at->second)])) return;
    }
}

bool feasible(const ContainerLoadingProblem& problem, const Container& container,
              const Packing& packing, const Point& point, const Orientation& o) {
    if (point.x + o.length > container.length || point.y + o.width > container.width ||
        point.z + o.height > container.fillHeight)
        return false;
    if (point.z > 0) {
        // The tops the base rests on do not overlap, so their areas add up. Checked first: high up,
        // most points fail here.
        const double base = static_cast<double>(o.length) * static_cast<double>(o.width);
        const double needed = problem.minSupportRatio * base;
        // The tolerance absorbs the rounding of ratio * base. At most half an area unit, so a base
        // a whole unit short is never accepted.
        const double enough = needed - std::min(0.5, 1e-9 * std::max(1.0, needed));
        double supported = 0.0;
        bool done = false;
        eachTopAt(packing, point.z, [&](int, const Box& box) {
            const int dx = shared(point.x, o.length, box.x, box.length);
            if (dx == 0) return false;
            const int dy = shared(point.y, o.width, box.y, box.width);
            if (dy == 0) return false;
            supported += static_cast<double>(dx) * static_cast<double>(dy);
            done = supported >= enough;
            return done;
        });
        if (!done) return false;
    }
    return !anyInRange(packing, point.x, point.x + o.length, [&](const Box& box) {
        return point.x < box.x + box.length && box.x < point.x + o.length &&
               point.y < box.y + box.width && box.y < point.y + o.width &&
               point.z < box.z + box.height && box.z < point.z + o.height;
    });
}

// Slides (x, y, z) back along one axis to the next box or the wall at 0; returns the coordinate on
// that axis.
int slide(const Packing& packing, int x, int y, int z, int axis) {
    int best = 0;
    if (axis == 0) {
        for (const Box& box : packing.boxes) {
            const bool inY = box.y <= y && y < box.y + box.width;
            const bool inZ = box.z <= z && z < box.z + box.height;
            if (inY && inZ && box.x + box.length <= x) best = std::max(best, box.x + box.length);
        }
        return best;
    }
    anyInRange(packing, x, x + 1, [&](const Box& box) {
        const bool inX = box.x <= x && x < box.x + box.length;
        const bool inY = box.y <= y && y < box.y + box.width;
        const bool inZ = box.z <= z && z < box.z + box.height;
        if (axis == 1) {
            if (inX && inZ && box.y + box.width <= y) best = std::max(best, box.y + box.width);
        } else {
            if (inX && inY && box.z + box.height <= z) best = std::max(best, box.z + box.height);
        }
        return false;
    });
    return best;
}

// How far the room reaches from a point along x, y and z: to the next box the ray meets, or the
// wall.
void freeRoom(const Container& container, const Packing& packing, const Point& point, int room[3]) {
    int endX = container.length;
    int endY = container.width;
    int endZ = container.fillHeight;
    // Along y and z only the boxes of the point's own cell can stop the ray.
    anyInRange(packing, point.x, point.x + 1, [&](const Box& box) {
        if (!(box.x <= point.x && point.x < box.x + box.length)) return false;
        const bool inY = box.y <= point.y && point.y < box.y + box.width;
        const bool inZ = box.z <= point.z && point.z < box.z + box.height;
        if (inZ && box.y >= point.y) endY = std::min(endY, box.y);
        if (inY && box.z >= point.z) endZ = std::min(endZ, box.z);
        return false;
    });
    // Along x: cell by cell, until one starts beyond the nearest box found.
    const int cellCount = static_cast<int>(packing.cells.size());
    for (int c = cellOf(packing, point.x); c < cellCount && c * packing.cellLength < endX; ++c) {
        for (int index : packing.cells[static_cast<std::size_t>(c)]) {
            const Box& box = packing.boxes[static_cast<std::size_t>(index)];
            if (box.x < point.x || box.x >= endX) continue;
            if (box.y <= point.y && point.y < box.y + box.width && box.z <= point.z &&
                point.z < box.z + box.height)
                endX = box.x;
        }
    }
    room[0] = endX - point.x;
    room[1] = endY - point.y;
    room[2] = endZ - point.z;
}

// Whether an item that leaves at `order`, put at `point`, would block a placed item or be blocked
// by one (a pair unloadingBlocks counts). Looks only at the cells that can hold such a box, and
// skips those whose orders are all on the wrong side.
bool blocks(const ContainerLoadingProblem& problem, const Packing& packing, int order, bool byHand,
            const Point& point, const Orientation& o) {
    const int cellCount = static_cast<int>(packing.cells.size());
    const int lowCell = cellOf(packing, point.x);
    const int highCell = cellOf(packing, point.x + o.length - 1);
    // Later stops: in front of it or on top.
    for (int c = lowCell; c < cellCount; ++c) {
        if (packing.cellHighOrder[static_cast<std::size_t>(c)] <= order) continue;
        for (int index : packing.cells[static_cast<std::size_t>(c)]) {
            const Box& box = packing.boxes[static_cast<std::size_t>(index)];
            if (box.order <= order) continue;
            if (inTheWay(problem, point.x, point.y, point.z, o.length, o.width, o.height, box.x,
                         box.y, box.z, box.length, box.width, box.height, box.byHand) != 0)
                return true;
        }
    }
    // Earlier stops: behind it or under it.
    for (int c = 0; c <= highCell; ++c) {
        if (packing.cellLowOrder[static_cast<std::size_t>(c)] >= order) continue;
        for (int index : packing.cells[static_cast<std::size_t>(c)]) {
            const Box& box = packing.boxes[static_cast<std::size_t>(index)];
            if (box.order == Box::kNoOrder || box.order >= order) continue;
            if (inTheWay(problem, box.x, box.y, box.z, box.length, box.width, box.height, point.x,
                         point.y, point.z, o.length, o.width, o.height, byHand) != 0)
                return true;
        }
    }
    return false;
}

void refreshOrderBounds(Packing& packing) {
    const std::size_t count = packing.cells.size();
    packing.cellLowOrder.assign(count, std::numeric_limits<int>::max());
    packing.cellHighOrder.assign(count, std::numeric_limits<int>::min());
    for (std::size_t c = 0; c < count; ++c) {
        for (int index : packing.cells[c]) {
            const int order = packing.boxes[static_cast<std::size_t>(index)].order;
            if (order == Box::kNoOrder) continue;
            packing.cellLowOrder[c] = std::min(packing.cellLowOrder[c], order);
            packing.cellHighOrder[c] = std::max(packing.cellHighOrder[c], order);
        }
    }
}

// For a stop without a placed box: no depth to stay within.
constexpr int kNoFront = std::numeric_limits<int>::max();

void noteFront(std::vector<std::pair<int, int>>& stopFront, const Box& box) {
    for (auto& [order, reached] : stopFront) {
        if (order == box.order) {
            reached = std::max(reached, box.x + box.length);
            return;
        }
    }
    stopFront.emplace_back(box.order, box.x + box.length);
}

// A cost at the three levels, compared level by level.
struct Cost {
    double level[3] = {0.0, 0.0, 0.0};
    static Cost of(const double (&weights)[3], double amount) {
        Cost cost;
        for (int l = 0; l < 3; ++l) cost.level[l] = weights[l] * amount;
        return cost;
    }
    Cost plus(const Cost& other) const {
        Cost sum;
        for (int l = 0; l < 3; ++l) sum.level[l] = level[l] + other.level[l];
        return sum;
    }
    bool below(const Cost& other) const {
        for (int l = 0; l < 3; ++l) {
            if (level[l] != other.level[l]) return level[l] < other.level[l];
        }
        return false;
    }
};

// How many pairs the item would add to unloadingBlocks.
int blockCount(const ContainerLoadingProblem& problem, const Packing& packing, int order,
               bool byHand, const Point& point, const Orientation& o) {
    int count = 0;
    for (const Box& box : packing.boxes) {
        if (box.order == Box::kNoOrder || box.order == order) continue;
        if (box.order > order) {
            count +=
                    inTheWay(problem, point.x, point.y, point.z, o.length, o.width, o.height, box.x,
                             box.y, box.z, box.length, box.width, box.height, box.byHand) != 0;
        } else {
            count += inTheWay(problem, box.x, box.y, box.z, box.length, box.width, box.height,
                              point.x, point.y, point.z, o.length, o.width, o.height, byHand) != 0;
        }
    }
    return count;
}

// The boxes a box at `point` would stand on, each with its share of the contact area.
void supportsOf(const Packing& packing, const Point& point, const Orientation& o,
                std::vector<std::pair<int, double>>& out) {
    out.clear();
    if (point.z == 0) return;
    double contact = 0.0;
    eachTopAt(packing, point.z, [&](int index, const Box& box) {
        const int dx = shared(point.x, o.length, box.x, box.length);
        if (dx == 0) return false;
        const int dy = shared(point.y, o.width, box.y, box.width);
        if (dy == 0) return false;
        const double area = static_cast<double>(dx) * static_cast<double>(dy);
        out.emplace_back(index, area);
        contact += area;
        return false;
    });
    if (contact <= 0.0) {
        out.clear();
        return;
    }
    for (auto& support : out) support.second /= contact;
}

// Whether an item of `weight` at `point` would put more on a placed box than its maxLoadOnTop.
bool overloads(const ContainerLoadingProblem& problem, const Packing& packing, double weight,
               const Point& point, const Orientation& o,
               std::vector<std::pair<int, double>>& supports,
               std::vector<std::pair<int, double>>& added) {
    if (point.z == 0 || weight <= 0.0) return false;
    // Most places stand on nothing that carries a limit: no shares to compute then.
    bool reachesLimit = false;
    eachTopAt(packing, point.z, [&](int index, const Box& box) {
        reachesLimit = packing.bearsLimit[static_cast<std::size_t>(index)] &&
                       shared(point.x, o.length, box.x, box.length) > 0 &&
                       shared(point.y, o.width, box.y, box.width) > 0;
        return reachesLimit;
    });
    if (!reachesLimit) return false;
    supportsOf(packing, point, o, supports);
    passDown(packing, supports, weight, added);
    for (const auto& [box, load] : added) {
        const auto& limit =
                problem.items[static_cast<std::size_t>(
                                      packing.boxes[static_cast<std::size_t>(box)].item)]
                        .maxLoadOnTop;
        if (limit && over(packing.carried[static_cast<std::size_t>(box)] + load,
                          static_cast<double>(*limit)))
            return true;
    }
    return false;
}

// For every box under `from`, directly or not, how many layers up `from` is at most; -1 for the
// others, 0 for `from` itself.
void reachDown(const Packing& packing, int from, std::vector<int>& reach) {
    reach.assign(packing.boxes.size(), -1);
    reach[static_cast<std::size_t>(from)] = 0;
    for (int b = from; b >= 0; --b) {
        const int at = reach[static_cast<std::size_t>(b)];
        if (at < 0) continue;
        for (int s = packing.supportStart[static_cast<std::size_t>(b)];
             s < packing.supportStart[static_cast<std::size_t>(b) + 1]; ++s) {
            int& below = reach[static_cast<std::size_t>(
                    packing.supportBox[static_cast<std::size_t>(s)])];
            below = std::max(below, at + 1);
        }
    }
}

// Whether `item` at `point` would stand on an item (or have one stand on it) against a stacking
// rule, or make a column taller than a maxStackLayers.
//
// A box placed under an earlier box's overhang does not count as carrying it here, as for the load
// limits. stackingViolations does count it. This only steers the decoder.
bool breaksStacking(const ContainerLoadingProblem& problem, const Packing& packing, int item,
                    const Point& point, const Orientation& o, std::vector<int>& reach) {
    const auto touches = [&](const Box& box) {
        return shared(point.x, o.length, box.x, box.length) > 0 &&
               shared(point.y, o.width, box.y, box.width) > 0;
    };
    if (problem.anyStackRule && problem.stackGroupOf[static_cast<std::size_t>(item)] >= 0) {
        bool broken = false;
        if (point.z > 0) {
            eachTopAt(packing, point.z, [&](int, const Box& box) {
                broken = touches(box) && problem.forbids(item, box.item);
                return broken;
            });
            if (broken) return true;
        }
        const int top = point.z + o.height;
        if (anyInRange(packing, point.x, point.x + o.length, [&](const Box& box) {
                return box.z == top && touches(box) && problem.forbids(box.item, item);
            }))
            return true;
    }
    if (!problem.anyLayerLimit) return false;
    // The layer it would be in, and the boxes right under it.
    int level = 1;
    int highest = -1;
    reach.assign(packing.boxes.size(), -1);
    if (point.z > 0) {
        eachTopAt(packing, point.z, [&](int index, const Box& box) {
            if (!touches(box)) return false;
            level = std::max(level, packing.level[static_cast<std::size_t>(index)] + 1);
            reach[static_cast<std::size_t>(index)] = 1;
            highest = std::max(highest, index);
            return false;
        });
    }
    const auto& own = problem.items[static_cast<std::size_t>(item)].maxStackLayers;
    if (own && level > *own) return true;
    for (int b = highest; b >= 0; --b) {
        const int at = reach[static_cast<std::size_t>(b)];
        if (at < 0) continue;
        const auto& limit = problem.items[static_cast<std::size_t>(
                                                  packing.boxes[static_cast<std::size_t>(b)].item)]
                                    .maxStackLayers;
        if (limit && packing.level[static_cast<std::size_t>(b)] +
                                     std::max(packing.above[static_cast<std::size_t>(b)], at) >
                             *limit)
            return true;
        for (int s = packing.supportStart[static_cast<std::size_t>(b)];
             s < packing.supportStart[static_cast<std::size_t>(b) + 1]; ++s) {
            int& below = reach[static_cast<std::size_t>(
                    packing.supportBox[static_cast<std::size_t>(s)])];
            below = std::max(below, at + 1);
        }
    }
    return false;
}

// What an item of `weight` at `point` would add to stackingExcess.
std::int64_t overloadExcess(const ContainerLoadingProblem& problem, const Packing& packing,
                            double weight, const Point& point, const Orientation& o,
                            std::vector<std::pair<int, double>>& supports,
                            std::vector<std::pair<int, double>>& added) {
    if (point.z == 0 || weight <= 0.0) return 0;
    supportsOf(packing, point, o, supports);
    passDown(packing, supports, weight, added);
    std::int64_t excess = 0;
    for (const auto& [box, load] : added) {
        const auto& limit =
                problem.items[static_cast<std::size_t>(
                                      packing.boxes[static_cast<std::size_t>(box)].item)]
                        .maxLoadOnTop;
        if (!limit) continue;
        const double carried = static_cast<double>(*limit);
        const double before = packing.carried[static_cast<std::size_t>(box)];
        const auto overBy = [carried](double total) -> std::int64_t {
            const double over = total - carried;
            const double tolerance = loadTolerance(total, carried);
            return over > tolerance ? static_cast<std::int64_t>(std::ceil(over - tolerance)) : 0;
        };
        excess += overBy(before + load) - overBy(before);
    }
    return excess;
}

// How far apart two footprints are: the larger of the gaps along x and y (0 where they overlap).
int floorGap(int ax, int al, int ay, int aw, int bx, int bl, int by, int bw) {
    const int gapX = std::max({0, bx - (ax + al), ax - (bx + bl)});
    const int gapY = std::max({0, by - (ay + aw), ay - (by + bw)});
    return std::max(gapX, gapY);
}

// Whether `item` at `point` would be closer to a placed item than a segregation rule allows.
bool tooClose(const ContainerLoadingProblem& problem, const Packing& packing, int item,
              const Point& point, const Orientation& o) {
    for (const Box& box : packing.boxes) {
        if (problem.segregationOf[static_cast<std::size_t>(box.item)] < 0) continue;
        const int keep = problem.separation(item, box.item);
        if (keep > 0 && floorGap(point.x, o.length, point.y, o.width, box.x, box.length, box.y,
                                 box.width) < keep)
            return true;
    }
    return false;
}

void addPoint(Packing& packing, const Container& container, int x, int y, int z, int position) {
    if (x >= container.length || y >= container.width || z >= container.fillHeight) return;
    const bool inside = anyInRange(packing, x, x + 1, [&](const Box& box) {
        return box.x <= x && x < box.x + box.length && box.y <= y && y < box.y + box.width &&
               box.z <= z && z < box.z + box.height;
    });
    if (inside) return;  // inside a placed item
    Point point;
    point.x = x;
    point.y = y;
    point.z = z;
    point.born = position;
    auto& points = packing.points;
    auto at = std::lower_bound(points.begin(), points.end(), point, before);
    for (auto same = at; same != points.end() && !before(point, *same); ++same) {
        if (same->died == Point::kOpen) return;  // already a free point
    }
    point.room[0] = -1;  // measured when first asked for
    points.insert(at, point);
}

// Records what a box about to be placed stands on (Packing::supportStart and what follows) and its
// layer. Returns whether a load limit is under it. Out of line: only problems with load or layer
// limits need it.
[[gnu::noinline]] bool recordSupports(const ContainerLoadingProblem& problem, Packing& packing,
                                      const Point& at, const Orientation& o, int item,
                                      std::vector<std::pair<int, double>>& supports) {
    supportsOf(packing, at, o, supports);
    bool reachesLimit = false;
    int level = 1;
    for (const auto& [below, share] : supports) {
        packing.supportBox.push_back(below);
        packing.supportShare.push_back(share);
        if (problem.anyLoadLimit)
            reachesLimit = reachesLimit || packing.bearsLimit[static_cast<std::size_t>(below)];
        if (problem.anyLayerLimit)
            level = std::max(level, packing.level[static_cast<std::size_t>(below)] + 1);
    }
    packing.supportStart.push_back(static_cast<int>(packing.supportBox.size()));
    if (problem.anyLoadLimit) {
        packing.bearsLimit.push_back(
                reachesLimit || problem.items[static_cast<std::size_t>(item)].maxLoadOnTop ? 1 : 0);
    }
    if (problem.anyLayerLimit) {
        packing.level.push_back(level);
        packing.above.push_back(0);
    }
    return reachesLimit;
}

// Raises Packing::above of the boxes under the one just placed.
[[gnu::noinline]] void raiseColumns(Packing& packing, int placed, std::vector<int>& reach) {
    reachDown(packing, placed, reach);
    for (std::size_t b = 0; b < reach.size(); ++b) {
        if (reach[b] > packing.above[b]) packing.above[b] = reach[b];
    }
}

void place(const ContainerLoadingProblem& problem, Packing& packing, const Container& container,
           const Point& at, const Orientation& o, int item, int position,
           std::vector<std::pair<int, double>>& supports,
           std::vector<std::pair<int, double>>& added, std::vector<int>& reach) {
    const bool reachesLimit =
            problem.trackSupports() && recordSupports(problem, packing, at, o, item, supports);
    Box box;
    box.item = item;
    box.position = position;
    box.x = at.x;
    box.y = at.y;
    box.z = at.z;
    box.length = o.length;
    box.width = o.width;
    box.height = o.height;
    const auto& unloadOrder = problem.items[static_cast<std::size_t>(item)].unloadOrder;
    if (unloadOrder) box.order = *unloadOrder;
    box.byHand = problem.items[static_cast<std::size_t>(item)].manualUnload;
    for (Point& point : packing.points) {
        if (point.died == Point::kOpen && box.x <= point.x && point.x < box.x + box.length &&
            box.y <= point.y && point.y < box.y + box.width && box.z <= point.z &&
            point.z < box.z + box.height)
            point.died = position;
    }
    const int index = static_cast<int>(packing.boxes.size());
    packing.boxes.push_back(box);
    if (problem.anyLayerLimit) raiseColumns(packing, index, reach);
    if (problem.anyLoadLimit) {
        // A load is read only on boxes that carry a limit.
        packing.carried.push_back(0.0);
        if (reachesLimit) addLoad(problem, packing, packing.boxes.size() - 1, supports, added);
    }
    for (int c = cellOf(packing, box.x); c <= cellOf(packing, box.x + box.length - 1); ++c) {
        const auto cell = static_cast<std::size_t>(c);
        packing.cells[cell].push_back(index);
        if (box.order != Box::kNoOrder) {
            packing.cellLowOrder[cell] = std::min(packing.cellLowOrder[cell], box.order);
            packing.cellHighOrder[cell] = std::max(packing.cellHighOrder[cell], box.order);
        }
    }
    const std::pair<int, int> top(box.z + box.height, index);
    packing.tops.insert(std::lower_bound(packing.tops.begin(), packing.tops.end(), top), top);
    // The new box may stop the rays of the free points.
    for (Point& point : packing.points) {
        if (point.died != Point::kOpen || point.room[0] < 0) continue;
        const bool inX = box.x <= point.x && point.x < box.x + box.length;
        const bool inY = box.y <= point.y && point.y < box.y + box.width;
        const bool inZ = box.z <= point.z && point.z < box.z + box.height;
        if (inY && inZ && box.x >= point.x)
            point.room[0] = std::min(point.room[0], box.x - point.x);
        if (inX && inZ && box.y >= point.y)
            point.room[1] = std::min(point.room[1], box.y - point.y);
        if (inX && inY && box.z >= point.z)
            point.room[2] = std::min(point.room[2], box.z - point.z);
    }
    const int farX = box.x + box.length;
    const int farY = box.y + box.width;
    const int farZ = box.z + box.height;
    addPoint(packing, container, farX, slide(packing, farX, box.y, box.z, 1), box.z, position);
    addPoint(packing, container, farX, box.y, slide(packing, farX, box.y, box.z, 2), position);
    addPoint(packing, container, slide(packing, box.x, farY, box.z, 0), farY, box.z, position);
    addPoint(packing, container, box.x, farY, slide(packing, box.x, farY, box.z, 2), position);
    addPoint(packing, container, slide(packing, box.x, box.y, farZ, 0), box.y, farZ, position);
    addPoint(packing, container, box.x, slide(packing, box.x, box.y, farZ, 1), farZ, position);
}

}  // namespace

void decode(const ContainerLoadingProblem& problem, int container, const std::vector<int>& members,
            Packing& out, int keep) {
    const Container& space = problem.containers[container];
    const int count = static_cast<int>(members.size());
    if (keep <= 0) {
        keep = 0;
        out.boxes.clear();
        out.points.clear();
        Point origin;
        origin.room[0] = space.length;
        origin.room[1] = space.width;
        origin.room[2] = space.fillHeight;
        out.points.push_back(origin);
        for (std::vector<int>& cell : out.cells) cell.clear();
        out.tops.clear();
        out.carried.clear();
        out.supportStart.assign(problem.trackSupports() ? 1 : 0, 0);
        out.supportBox.clear();
        out.supportShare.clear();
        out.bearsLimit.clear();
        out.level.clear();
        out.above.clear();
    } else {
        truncate(problem, out, keep);
    }
    // One cell per 16 items, up to kCells: for a short list, cells cost more than they save. The
    // cells never change the result.
    const int cells = std::clamp(count / 16, 1, kCells);
    if (static_cast<int>(out.cells.size()) != cells) {
        out.cellLength = std::max(1, (space.length + cells - 1) / cells);
        out.cells.assign(static_cast<std::size_t>(cells), std::vector<int>());
        for (std::size_t b = 0; b < out.boxes.size(); ++b) {
            const Box& box = out.boxes[b];
            for (int c = cellOf(out, box.x); c <= cellOf(out, box.x + box.length - 1); ++c)
                out.cells[static_cast<std::size_t>(c)].push_back(static_cast<int>(b));
        }
    }
    if (problem.anyUnloadOrder) refreshOrderBounds(out);
    out.members.assign(members.begin(), members.end());
    out.boxOf.resize(static_cast<std::size_t>(count));

    std::vector<std::pair<int, double>> supports;
    std::vector<std::pair<int, double>> added;
    std::vector<int> reach;
    // Per unloadOrder, how deep its placed boxes reach (the largest x + length).
    std::vector<std::pair<int, int>> stopFront;
    if (problem.anyUnloadOrder) {
        for (const Box& placed : out.boxes) {
            if (placed.order != Box::kNoOrder) noteFront(stopFront, placed);
        }
    }
    // The weight placed so far, for the optional items.
    const bool weighed = problem.anyOptional && space.maxWeight.has_value();
    std::int64_t placedWeight = 0;
    if (weighed) {
        for (const Box& kept : out.boxes)
            placedWeight += problem.items[static_cast<std::size_t>(kept.item)].weight;
    }
    for (int position = keep; position < count; ++position) {
        const int item = members[static_cast<std::size_t>(position)];
        const Item& box = problem.items[static_cast<std::size_t>(item)];
        if ((weighed && box.optional && placedWeight + box.weight > *space.maxWeight) ||
            !problem.allowed(item, container)) {
            out.boxOf[static_cast<std::size_t>(position)] = -1;
            continue;
        }
        const int smallest = problem.smallestSide[static_cast<std::size_t>(item)];
        const int first = problem.orientationStart[static_cast<std::size_t>(item)];
        const int last = problem.orientationStart[static_cast<std::size_t>(item) + 1];
        // The class of a place: 0 = breaks nothing and is within the depth its stop has reached; 1
        // = breaks nothing, beyond that depth; 2 = breaks an unloading order or a stop zone; 3 =
        // breaks a load limit, a stacking rule, a layer limit or a segregation distance. Each class
        // keeps its first point and the orientation there that divides the room best. Without
        // orders and limits every place is of class 0.
        const bool ordered = problem.anyUnloadOrder && box.unloadOrder.has_value();
        const bool limited = problem.anyLoadLimit && box.weight > 0;
        const bool stacked = problem.anyStackRule || problem.anyLayerLimit;
        const int itemClass = problem.anyApartDistance
                                      ? problem.segregationOf[static_cast<std::size_t>(item)]
                                      : -1;
        const bool spaced =
                itemClass >= 0 && problem.keepsDistance[static_cast<std::size_t>(itemClass)];
        const double weight = static_cast<double>(box.weight);
        const int topBase = box.bottomOnly ? 0 : space.fillHeight - smallest;
        int front = kNoFront;
        if (ordered) {
            for (const auto& [order, reached] : stopFront) {
                if (order == *box.unloadOrder) front = reached;
            }
        }
        int chosenPoint[4] = {-1, -1, -1, -1};
        int chosenOrientation[4] = {-1, -1, -1, -1};
        int chosenFit[4] = {-1, -1, -1, -1};
        const int pointCount = static_cast<int>(out.points.size());
        for (int k = 0; k < pointCount && chosenPoint[0] < 0; ++k) {
            Point& point = out.points[static_cast<std::size_t>(k)];
            // The points are sorted by x: from here on none is within the stop's depth.
            if (chosenPoint[1] >= 0 && point.x >= front) break;
            if (point.died != Point::kOpen) continue;
            if (point.x + smallest > space.length || point.y + smallest > space.width ||
                point.z > topBase)
                continue;
            if (point.room[0] < 0) freeRoom(space, out, point, point.room);
            if (point.room[0] < smallest || point.room[1] < smallest || point.room[2] < smallest)
                continue;
            for (int o = first; o < last; ++o) {
                const Orientation& orientation = problem.orientations[static_cast<std::size_t>(o)];
                if (orientation.length > point.room[0] || orientation.width > point.room[1] ||
                    orientation.height > point.room[2])
                    continue;
                if (!feasible(problem, space, out, point, orientation)) continue;
                int kind = 0;
                if ((limited &&
                     overloads(problem, out, weight, point, orientation, supports, added)) ||
                    (stacked && breaksStacking(problem, out, item, point, orientation, reach)) ||
                    (spaced && tooClose(problem, out, item, point, orientation)))
                    kind = 3;
                else if (ordered &&
                         (blocks(problem, out, *box.unloadOrder, box.manualUnload, point,
                                 orientation) ||
                          outsideZone(problem, container, item, point.x, orientation.length)))
                    kind = 2;
                else if (point.x + orientation.length > front)
                    kind = 1;
                if (chosenPoint[kind] >= 0 && chosenPoint[kind] != k) continue;
                int fit = 0;
                if (last - first > 1) {
                    const int* room = point.room;
                    fit = (room[0] % orientation.length == 0 ? 1 : 0) +
                          (room[1] % orientation.width == 0 ? 1 : 0) +
                          (room[2] % orientation.height == 0 ? 1 : 0);
                    // For an item with an order, the shallowest orientation first: a stop builds a
                    // thin wall across the space, not a long row.
                    if (ordered) fit += 4 * (kMaxLength - orientation.length);
                }
                if (fit > chosenFit[kind]) {
                    chosenPoint[kind] = k;
                    chosenOrientation[kind] = o;
                    chosenFit[kind] = fit;
                }
            }
        }
        int kind = chosenPoint[0] >= 0 ? 0 : chosenPoint[1] >= 0 ? 1 : -1;
        if (kind < 0) {
            // Every place left breaks something: take the cheapest by the weights of the solve, or
            // leave the item out if that costs less. Of equal costs, blocking wins over
            // overloading, and either over leaving the item out.
            const BreakWeights& weights = problem.breakWeights;
            Cost best = Cost::of(box.optional ? weights.optional : weights.unplaced,
                                 static_cast<double>(box.priority));
            // Only the first place of each class is priced.
            for (int candidate : {3, 2}) {
                if (chosenPoint[candidate] < 0) continue;
                const Point& point = out.points[static_cast<std::size_t>(chosenPoint[candidate])];
                const Orientation& orientation = problem.orientations[static_cast<std::size_t>(
                        chosenOrientation[candidate])];
                Cost cost = Cost::of(weights.blocking,
                                     ordered ? static_cast<double>(blockCount(
                                                       problem, out, *box.unloadOrder,
                                                       box.manualUnload, point, orientation))
                                             : 0.0);
                if (outsideZone(problem, container, item, point.x, orientation.length))
                    cost = cost.plus(Cost::of(weights.zone, 1.0));
                if (candidate == 3) {
                    if (limited)
                        cost = cost.plus(Cost::of(
                                weights.overload,
                                static_cast<double>(overloadExcess(problem, out, weight, point,
                                                                   orientation, supports, added))));
                    // Counted once per place, however many it breaks.
                    if (stacked && breaksStacking(problem, out, item, point, orientation, reach))
                        cost = cost.plus(Cost::of(weights.stacking, 1.0));
                    if (spaced && tooClose(problem, out, item, point, orientation))
                        cost = cost.plus(Cost::of(weights.segregation, 1.0));
                }
                if (!best.below(cost)) {
                    best = cost;
                    kind = candidate;
                }
            }
        }
        if (kind < 0) {
            out.boxOf[static_cast<std::size_t>(position)] = -1;
            continue;
        }
        out.boxOf[static_cast<std::size_t>(position)] = static_cast<int>(out.boxes.size());
        placedWeight += box.weight;
        const Point at = out.points[static_cast<std::size_t>(chosenPoint[kind])];
        place(problem, out, space, at,
              problem.orientations[static_cast<std::size_t>(chosenOrientation[kind])], item,
              position, supports, added, reach);
        if (ordered) noteFront(stopFront, out.boxes.back());
    }

    out.loadedVolume = 0;
    out.loadedWeight = 0;
    out.usedLength = 0;
    for (const Box& box : out.boxes) {
        out.loadedVolume += static_cast<std::int64_t>(box.length) * box.width *
                            static_cast<std::int64_t>(box.height);
        out.loadedWeight += problem.items[static_cast<std::size_t>(box.item)].weight;
        out.usedLength = std::max(out.usedLength, box.x + box.length);
    }
    out.stackingExcess = -1;
    out.unloadingBlocks = -1;
    out.balancePerMille = -1;
    out.stackingViolations = -1;
    out.balanceExcess = -1;
    out.unplacedCost = -1;
    out.segregationPairs = -1;
    out.axleExcess = -1;
}

bool wouldBlock(const ContainerLoadingProblem& problem, const Packing& packing, int order,
                bool byHand, const Point& point, const Orientation& o) {
    return blocks(problem, packing, order, byHand, point, o);
}

int pairsAdded(const ContainerLoadingProblem& problem, const Packing& packing, int order,
               bool byHand, const Point& point, const Orientation& o) {
    return blockCount(problem, packing, order, byHand, point, o);
}

void measureRoom(const ContainerLoadingProblem& problem, int container, const Packing& packing,
                 const Point& point, int room[3]) {
    freeRoom(problem.containers[static_cast<std::size_t>(container)], packing, point, room);
}

std::int64_t stackingExcess(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (packing.stackingExcess >= 0) return packing.stackingExcess;
    packing.stackingExcess = 0;
    if (!problem.anyLoadLimit) return 0;
    const std::vector<Box>& boxes = packing.boxes;
    const std::size_t count = boxes.size();
    bool limited = false;
    for (const Box& box : boxes) {
        limited = limited || problem.items[static_cast<std::size_t>(box.item)].maxLoadOnTop;
    }
    if (!limited) return 0;

    // Top down: a box is reached after everything that rests on it.
    std::vector<std::size_t> order(count);
    for (std::size_t i = 0; i < count; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&boxes](std::size_t a, std::size_t b) { return boxes[a].z > boxes[b].z; });
    std::vector<double> load(count, 0.0);
    std::vector<std::pair<std::size_t, double>> below;
    for (std::size_t index : order) {
        const Box& box = boxes[index];
        if (box.z == 0) continue;  // the floor carries it
        const double passed =
                static_cast<double>(problem.items[static_cast<std::size_t>(box.item)].weight) +
                load[index];
        if (passed == 0.0) continue;
        below.clear();
        double contact = 0.0;
        for (std::size_t other = 0; other < count; ++other) {
            const Box& under = boxes[other];
            if (under.z + under.height != box.z) continue;
            const int dx = shared(box.x, box.length, under.x, under.length);
            if (dx == 0) continue;
            const int dy = shared(box.y, box.width, under.y, under.width);
            if (dy == 0) continue;
            const double area = static_cast<double>(dx) * static_cast<double>(dy);
            below.emplace_back(other, area);
            contact += area;
        }
        // A guard: the decoder places nothing above the floor without support.
        if (contact <= 0.0) continue;
        for (const auto& [other, area] : below) load[other] += passed * area / contact;
    }
    std::int64_t excess = 0;
    for (std::size_t index = 0; index < count; ++index) {
        const auto& limit = problem.items[static_cast<std::size_t>(boxes[index].item)].maxLoadOnTop;
        if (!limit) continue;
        const double carried = static_cast<double>(*limit);
        const double over = load[index] - carried;
        // Rounded up to a whole unit. The tolerance is relative, since the rounding of the shares
        // grows with the load; it stays below 0.1 of a unit up to loads of 1e11.
        const double tolerance = loadTolerance(load[index], carried);
        if (over > tolerance) excess += static_cast<std::int64_t>(std::ceil(over - tolerance));
    }
    packing.stackingExcess = excess;
    return excess;
}

std::int64_t unloadingBlocks(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (packing.unloadingBlocks >= 0) return packing.unloadingBlocks;
    packing.unloadingBlocks = 0;
    if (!problem.anyUnloadOrder) return 0;
    const std::vector<Box>& boxes = packing.boxes;
    std::int64_t blocks = 0;
    for (const Box& a : boxes) {
        if (a.order == Box::kNoOrder) continue;
        for (const Box& b : boxes) {
            if (b.order == Box::kNoOrder || !(a.order < b.order)) continue;
            if (inTheWay(problem, a, b) != 0) ++blocks;
        }
    }
    packing.unloadingBlocks = blocks;
    return blocks;
}

std::int64_t zoneCrossings(const ContainerLoadingProblem& problem, int container,
                           const Packing& packing) {
    if (!problem.anyStopZone) return 0;
    std::int64_t crossings = 0;
    for (const Box& box : packing.boxes)
        crossings += outsideZone(problem, container, box.item, box.x, box.length) ? 1 : 0;
    return crossings;
}

void unloadingPairs(const ContainerLoadingProblem& problem, const Packing& packing,
                    std::vector<Container::UnloadingViolation>& out) {
    out.clear();
    if (!problem.anyUnloadOrder) return;
    for (const Box& a : packing.boxes) {
        if (a.order == Box::kNoOrder) continue;
        for (const Box& b : packing.boxes) {
            if (b.order == Box::kNoOrder || !(a.order < b.order)) continue;
            const int kind = inTheWay(problem, a, b);
            if (kind != 0) out.push_back({b.item, a.item, kind == 2});
        }
    }
}

int balancePerMille(const ContainerLoadingProblem& problem, int container, const Packing& packing) {
    if (packing.balancePerMille >= 0) return packing.balancePerMille;
    const Container& space = problem.containers[static_cast<std::size_t>(container)];
    double weight = 0.0;
    double momentX = 0.0;
    double momentY = 0.0;
    for (const Box& box : packing.boxes) {
        const double w =
                static_cast<double>(problem.items[static_cast<std::size_t>(box.item)].weight);
        weight += w;
        momentX += w * (static_cast<double>(box.x) + 0.5 * static_cast<double>(box.length));
        momentY += w * (static_cast<double>(box.y) + 0.5 * static_cast<double>(box.width));
    }
    int result = 0;
    if (weight > 0.0) {
        const double halfLength = 0.5 * static_cast<double>(space.length);
        const double halfWidth = 0.5 * static_cast<double>(space.width);
        const double dx = momentX / weight - halfLength;
        const double dy = momentY / weight - halfWidth;
        const double share = std::sqrt(dx * dx + dy * dy) /
                             std::sqrt(halfLength * halfLength + halfWidth * halfWidth);
        result = static_cast<int>(std::floor(1000.0 * share + 0.5));
    }
    packing.balancePerMille = result;
    return result;
}

// The costs of the unplaced items, kept with the decode.
void tallyUnplaced(const ContainerLoadingProblem& problem, const Packing& packing) {
    packing.unplacedCost = 0;
    packing.optionalCost = 0;
    packing.optionalWeight = 0;
    for (std::size_t position = 0; position < packing.members.size(); ++position) {
        if (packing.boxOf[position] >= 0) continue;
        const Item& item = problem.items[static_cast<std::size_t>(packing.members[position])];
        if (item.optional) {
            packing.optionalCost += item.priority;
            packing.optionalWeight += item.weight;
        } else {
            packing.unplacedCost += item.priority;
        }
    }
}

std::int64_t unplacedCost(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (!problem.anyOptional && !problem.anyPriority) return packing.unplaced();
    if (packing.unplacedCost < 0) tallyUnplaced(problem, packing);
    return packing.unplacedCost;
}

std::int64_t optionalCost(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (!problem.anyOptional) return 0;
    if (packing.unplacedCost < 0) tallyUnplaced(problem, packing);
    return packing.optionalCost;
}

std::int64_t unplacedOptionalWeight(const ContainerLoadingProblem& problem,
                                    const Packing& packing) {
    if (!problem.anyOptional) return 0;
    if (packing.unplacedCost < 0) tallyUnplaced(problem, packing);
    return packing.optionalWeight;
}

std::int64_t segregationPairs(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (packing.segregationPairs >= 0) return packing.segregationPairs;
    packing.segregationPairs = 0;
    if (!problem.anySegregation) return 0;
    std::vector<const Box*> classed;
    for (const Box& box : packing.boxes) {
        if (problem.segregationOf[static_cast<std::size_t>(box.item)] >= 0) classed.push_back(&box);
    }
    std::int64_t pairs = 0;
    for (std::size_t i = 0; i < classed.size(); ++i) {
        for (std::size_t j = i + 1; j < classed.size(); ++j) {
            const Box& a = *classed[i];
            const Box& b = *classed[j];
            const int keep = problem.separation(a.item, b.item);
            if (keep == -1 || (keep > 0 && floorGap(a.x, a.length, a.y, a.width, b.x, b.length, b.y,
                                                    b.width) < keep))
                ++pairs;
        }
    }
    packing.segregationPairs = pairs;
    return pairs;
}

namespace {

// The axle loads stage by stage, each with the size of the numbers it was computed from (for the
// tolerance of axleExcess).
void axleLoads(const ContainerLoadingProblem& problem, int container, const Packing& packing,
               std::vector<AxleStage>& out, std::vector<double>* scales) {
    out.clear();
    if (scales != nullptr) scales->clear();
    const Container& space = problem.containers[static_cast<std::size_t>(container)];
    if (space.axleGroups.size() != 2) return;
    const AxleGroup& front = space.axleGroups[0];
    const AxleGroup& rear = space.axleGroups[1];
    const double pf = static_cast<double>(front.position);
    const double pr = static_cast<double>(rear.position);
    const double span = pr - pf;
    // A weight w at x puts w (pr - x) / span on the front group and the rest on the rear. For a
    // load of weight W and moment M about x = 0: front = (pr W - M) / span.
    double emptyFront = 0.0;
    double emptyRear = 0.0;
    if (front.emptyLoad || rear.emptyLoad) {
        emptyFront = front.emptyLoad ? static_cast<double>(*front.emptyLoad) : 0.0;
        emptyRear = rear.emptyLoad ? static_cast<double>(*rear.emptyLoad) : 0.0;
    } else if (space.tareWeight) {
        const double tare = static_cast<double>(*space.tareWeight);
        const double middle = 0.5 * static_cast<double>(space.length);
        emptyFront = tare * (pr - middle) / span;
        emptyRear = tare - emptyFront;
    }
    // Weight and moment are summed afresh at each stage: subtracting the leaving items would carry
    // the rounding along.
    std::vector<int> stops;
    for (const Box& box : packing.boxes) {
        const auto& order = problem.items[static_cast<std::size_t>(box.item)].unloadOrder;
        if (order) stops.push_back(*order);
    }
    std::sort(stops.begin(), stops.end());
    stops.erase(std::unique(stops.begin(), stops.end()), stops.end());
    const auto stage = [&](std::optional<int> afterStop) {
        double weight = 0.0;
        double moment = 0.0;
        double size = 0.0;
        for (const Box& box : packing.boxes) {
            const Item& item = problem.items[static_cast<std::size_t>(box.item)];
            if (afterStop && item.unloadOrder && *item.unloadOrder <= *afterStop) continue;
            const double w = static_cast<double>(item.weight);
            const double m =
                    w * (static_cast<double>(box.x) + 0.5 * static_cast<double>(box.length));
            weight += w;
            moment += m;
            size += std::fabs(m);
        }
        const double onFront = (pr * weight - moment) / span;
        out.push_back({afterStop, {emptyFront + onFront, emptyRear + (weight - onFront)}});
        if (scales != nullptr) {
            scales->push_back(weight +
                              ((std::fabs(pf) + std::fabs(pr)) * weight + size) / std::fabs(span) +
                              std::fabs(emptyFront) + std::fabs(emptyRear));
        }
    };
    stage(std::nullopt);
    for (int stop : stops) stage(stop);
}

}  // namespace

void axleStages(const ContainerLoadingProblem& problem, int container, const Packing& packing,
                std::vector<AxleStage>& out) {
    axleLoads(problem, container, packing, out, nullptr);
}

std::int64_t axleExcess(const ContainerLoadingProblem& problem, int container,
                        const Packing& packing) {
    if (packing.axleExcess >= 0) return packing.axleExcess;
    packing.axleExcess = 0;
    const Container& space = problem.containers[static_cast<std::size_t>(container)];
    // An empty vehicle is not on the road.
    if (space.axleGroups.size() != 2 || packing.boxes.empty()) return 0;
    std::vector<AxleStage> stages;
    std::vector<double> scales;
    axleLoads(problem, container, packing, stages, &scales);
    std::int64_t worst = 0;
    for (std::size_t s = 0; s < stages.size(); ++s) {
        // Each group's excess, rounded up to a whole unit. The tolerance is relative (about 1e-11),
        // so a load computed to exactly its limit does not count.
        std::int64_t over = 0;
        for (std::size_t g = 0; g < 2; ++g) {
            const double limit = static_cast<double>(space.axleGroups[g].maxLoad);
            const double excess = stages[s].loads[g] - limit;
            const double tolerance = std::max(1e-6, 1e-11 * (scales[s] + limit));
            if (excess > tolerance)
                over += static_cast<std::int64_t>(std::ceil(excess - tolerance));
        }
        worst = std::max(worst, over);
    }
    packing.axleExcess = worst;
    return worst;
}

std::int64_t stackingViolations(const ContainerLoadingProblem& problem, const Packing& packing) {
    if (packing.stackingViolations >= 0) return packing.stackingViolations;
    packing.stackingViolations = 0;
    if (!problem.anyStackRule && !problem.anyLayerLimit) return 0;
    const std::vector<Box>& boxes = packing.boxes;
    const std::size_t count = boxes.size();
    // Bottom up: what an item stands on is reached before it.
    std::vector<std::size_t> order(count);
    for (std::size_t i = 0; i < count; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&boxes](std::size_t a, std::size_t b) { return boxes[a].z < boxes[b].z; });
    std::vector<std::size_t> underStart(count + 1, 0);
    std::vector<std::size_t> under;  // per box in `order`, the boxes right under it
    std::vector<int> level(count, 1);
    std::int64_t violations = 0;
    for (std::size_t k = 0; k < count; ++k) {
        const Box& box = boxes[order[k]];
        for (std::size_t other = 0; other < count && box.z > 0; ++other) {
            const Box& below = boxes[other];
            if (below.z + below.height != box.z ||
                shared(box.x, box.length, below.x, below.length) == 0 ||
                shared(box.y, box.width, below.y, below.width) == 0)
                continue;
            under.push_back(other);
            level[order[k]] = std::max(level[order[k]], level[other] + 1);
            if (problem.anyStackRule && problem.forbids(box.item, below.item)) ++violations;
        }
        underStart[k + 1] = under.size();
    }
    if (problem.anyLayerLimit) {
        // Top down: everything on an item is reached before it.
        std::vector<int> above(count, 0);
        for (std::size_t k = count; k-- > 0;) {
            for (std::size_t u = underStart[k]; u < underStart[k + 1]; ++u)
                above[under[u]] = std::max(above[under[u]], above[order[k]] + 1);
        }
        for (std::size_t b = 0; b < count; ++b) {
            const auto& limit =
                    problem.items[static_cast<std::size_t>(boxes[b].item)].maxStackLayers;
            if (limit && level[b] + above[b] > *limit) violations += level[b] + above[b] - *limit;
        }
    }
    packing.stackingViolations = violations;
    return violations;
}

std::int64_t balanceExcess(const ContainerLoadingProblem& problem, int container,
                           const Packing& packing) {
    if (packing.balanceExcess >= 0) return packing.balanceExcess;
    packing.balanceExcess = 0;
    const Container& space = problem.containers[static_cast<std::size_t>(container)];
    if (!space.maxOffsetLength && !space.maxOffsetWidth) return 0;
    double weight = 0.0;
    double momentX = 0.0;
    double momentY = 0.0;
    for (const Box& box : packing.boxes) {
        const double w =
                static_cast<double>(problem.items[static_cast<std::size_t>(box.item)].weight);
        weight += w;
        momentX += w * (static_cast<double>(box.x) + 0.5 * static_cast<double>(box.length));
        momentY += w * (static_cast<double>(box.y) + 0.5 * static_cast<double>(box.width));
    }
    if (weight <= 0.0) return 0;
    std::int64_t excess = 0;
    // In percent of the half size, rounded up; the tolerance absorbs the rounding of the moments.
    const auto beyond = [&excess](double centre, double half, const std::optional<double>& limit) {
        if (!limit) return;
        const double over = 100.0 * (std::fabs(centre - half) / half - *limit);
        if (over > 1e-6) excess += static_cast<std::int64_t>(std::ceil(over - 1e-6));
    };
    beyond(momentX / weight, 0.5 * static_cast<double>(space.length), space.maxOffsetLength);
    beyond(momentY / weight, 0.5 * static_cast<double>(space.width), space.maxOffsetWidth);
    packing.balanceExcess = excess;
    return excess;
}

}  // namespace cl
