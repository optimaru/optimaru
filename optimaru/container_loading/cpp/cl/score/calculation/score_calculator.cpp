#include "cl/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cl/constraints.hpp"
#include "cl/score/calculation/packing.hpp"

namespace cl {

namespace {

void checkSize(const std::string& what, int length, int width, int height) {
    for (int side : {length, width, height}) {
        if (side <= 0 || side > kMaxLength) {
            throw std::invalid_argument(what + ": length, width and height must be between 1 and " +
                                        std::to_string(kMaxLength));
        }
    }
}

void validate(const ContainerLoadingProblem& problem) {
    if (!(problem.minSupportRatio > 0.0) || !(problem.minSupportRatio <= 1.0))
        throw std::invalid_argument("min_support_ratio must be above 0 and at most 1");
    if (problem.containers.empty() && !problem.items.empty())
        throw std::invalid_argument("a problem with items needs at least one container");
    std::unordered_set<std::string> ids;
    for (const Container& container : problem.containers) {
        if (!ids.insert(container.id).second)
            throw std::invalid_argument("container ids must be unique: '" + container.id + "'");
        const std::string what = "container '" + container.id + "'";
        checkSize(what, container.length, container.width, container.height);
        if (container.maxWeight && *container.maxWeight < 0)
            throw std::invalid_argument(what + ": max_weight must be >= 0");
        if (!std::isfinite(container.cost) || container.cost < 0.0)
            throw std::invalid_argument(what + ": cost must be finite and >= 0");
        if (container.maxStackHeight &&
            (*container.maxStackHeight <= 0 || *container.maxStackHeight > kMaxLength)) {
            throw std::invalid_argument(what + ": max_stack_height must be between 1 and " +
                                        std::to_string(kMaxLength));
        }
        if (container.tareWeight &&
            (*container.tareWeight < 0 || *container.tareWeight > kMaxLimit))
            throw std::invalid_argument(what + ": tare_weight must be between 0 and " +
                                        std::to_string(kMaxLimit));
        if (!container.axleGroups.empty() && container.axleGroups.size() != 2)
            throw std::invalid_argument(what +
                                        ": axle_groups must be two (front and rear) or none");
        for (const AxleGroup& axle : container.axleGroups) {
            if (axle.id.empty()) throw std::invalid_argument(what + ": an axle group has no id");
            if (std::abs(static_cast<std::int64_t>(axle.position)) > 10 * kMaxLength)
                throw std::invalid_argument(what + ": axle group '" + axle.id + "' is too far");
            if (axle.maxLoad < 0 || axle.maxLoad > kMaxLimit ||
                (axle.emptyLoad && (*axle.emptyLoad < 0 || *axle.emptyLoad > kMaxLimit)))
                throw std::invalid_argument(what + ": axle group '" + axle.id +
                                            "': max_load and empty_load must be between 0 and " +
                                            std::to_string(kMaxLimit));
        }
        if (container.axleGroups.size() == 2) {
            if (container.axleGroups[0].id == container.axleGroups[1].id)
                throw std::invalid_argument(what + ": axle group ids must be unique");
            if (container.axleGroups[0].position == container.axleGroups[1].position)
                throw std::invalid_argument(what + ": the two axle groups must be apart");
            const bool frontEmpty = container.axleGroups[0].emptyLoad.has_value();
            const bool rearEmpty = container.axleGroups[1].emptyLoad.has_value();
            if (frontEmpty != rearEmpty)
                throw std::invalid_argument(what +
                                            ": give both axle groups an empty_load or neither");
            if (frontEmpty && container.tareWeight)
                throw std::invalid_argument(what + ": tare_weight or the empty loads, not both");
        }
        if (container.dimDivisor &&
            (*container.dimDivisor < 1 || *container.dimDivisor > kMaxBreak))
            throw std::invalid_argument(what + ": dim_divisor must be between 1 and " +
                                        std::to_string(kMaxBreak));
        if (container.zone && container.zone->empty())
            throw std::invalid_argument(what + ": an empty zone");
        for (const auto& [name, share] :
             {std::pair{"max_offset_length", container.maxOffsetLength},
              std::pair{"max_offset_width", container.maxOffsetWidth}}) {
            if (share && !(*share >= 0.0 && *share <= 1.0))
                throw std::invalid_argument(what + ": " + name + " must be between 0 and 1");
        }
    }
    ids.clear();
    for (const Item& item : problem.items) {
        if (!ids.insert(item.id).second)
            throw std::invalid_argument("item ids must be unique: '" + item.id + "'");
        const std::string what = "item '" + item.id + "'";
        checkSize(what, item.length, item.width, item.height);
        if (item.weight < 0 || item.weight > kMaxWeight) {
            throw std::invalid_argument(what + ": weight must be between 0 and " +
                                        std::to_string(kMaxWeight));
        }
        if (item.maxLoadOnTop && *item.maxLoadOnTop < 0)
            throw std::invalid_argument(what + ": max_load_on_top must be >= 0");
        if (item.unloadOrder && *item.unloadOrder == std::numeric_limits<int>::min())
            throw std::invalid_argument(what + ": unload_order must be above " +
                                        std::to_string(std::numeric_limits<int>::min()));
        if (item.maxStackLayers &&
            (*item.maxStackLayers < 1 || *item.maxStackLayers > kMaxLayers)) {
            throw std::invalid_argument(what + ": max_stack_layers must be between 1 and " +
                                        std::to_string(kMaxLayers));
        }
        if (item.priority < 1 || item.priority > kMaxPriority) {
            throw std::invalid_argument(what + ": priority must be between 1 and " +
                                        std::to_string(kMaxPriority));
        }
    }
    std::unordered_set<std::string> grouped;
    for (const Item& item : problem.items) {
        if (item.group) grouped.insert(*item.group);
    }
    ids.clear();
    for (const GroupRule& rule : problem.groupRules) {
        if (!ids.insert(rule.id).second)
            throw std::invalid_argument("group rule ids must be unique: '" + rule.id + "'");
        if (grouped.count(rule.id) == 0)
            throw std::invalid_argument("group rule '" + rule.id + "': no item has this group");
    }
    if (problem.reachLength < 0 || problem.reachLength > kMaxLength)
        throw std::invalid_argument("reach_length must be between 0 and " +
                                    std::to_string(kMaxLength));
    std::unordered_set<int> zoned;
    for (const StopZone& zone : problem.stopZones) {
        if (zone.length <= 0 || zone.length > kMaxLength)
            throw std::invalid_argument("stop_zones: a length must be between 1 and " +
                                        std::to_string(kMaxLength));
        if (!zoned.insert(zone.unloadOrder).second)
            throw std::invalid_argument("stop_zones: unload_order " +
                                        std::to_string(zone.unloadOrder) + " has two zones");
    }
    for (const StackingRule& rule : problem.stackingRules) {
        if (rule.top.empty() || rule.bottom.empty())
            throw std::invalid_argument("a stacking rule names an empty stack group");
    }
    for (const SegregationRule& rule : problem.segregationRules) {
        if (rule.a.empty() || rule.b.empty())
            throw std::invalid_argument("a segregation rule names an empty class");
        if (rule.minDistance && (*rule.minDistance <= 0 || *rule.minDistance > kMaxLength)) {
            throw std::invalid_argument("segregation rule '" + rule.a + "' / '" + rule.b +
                                        "': distance must be between 1 and " +
                                        std::to_string(kMaxLength));
        }
    }
    for (const Container& container : problem.containers) {
        for (const std::string& tag : container.tags) {
            if (tag.empty())
                throw std::invalid_argument("container '" + container.id + "': an empty tag");
            for (const Container& other : problem.containers) {
                if (other.id == tag) {
                    throw std::invalid_argument(
                            "container '" + container.id + "': its tag '" + tag + "' is " +
                            (&other == &container ? "its own id" : "another container's id"));
                }
            }
        }
    }
    for (std::size_t t = 0; t < problem.rateTables.size(); ++t) {
        const RateTable& table = problem.rateTables[t];
        const std::string name = table.zone ? "the rate table of zone '" + *table.zone + "'"
                                            : std::string("the rate table without a zone");
        if (table.zone && table.zone->empty())
            throw std::invalid_argument("a rate table has an empty zone");
        for (std::size_t u = 0; u < t; ++u) {
            if (problem.rateTables[u].zone == table.zone)
                throw std::invalid_argument(name + " is given twice: one rate table per zone");
        }
        if (table.breaks.empty()) throw std::invalid_argument(name + " has no breaks");
        for (std::size_t b = 0; b < table.breaks.size(); ++b) {
            const RateBreak& rateBreak = table.breaks[b];
            if (rateBreak.maxWeight < 0 || rateBreak.maxWeight > kMaxBreak)
                throw std::invalid_argument(name + ": a break's max_weight must be between 0 and " +
                                            std::to_string(kMaxBreak));
            if (!std::isfinite(rateBreak.price) || rateBreak.price < 0.0)
                throw std::invalid_argument(name + ": a price must be finite and >= 0");
            if (b > 0 && rateBreak.maxWeight <= table.breaks[b - 1].maxWeight)
                throw std::invalid_argument(name +
                                            ": the breaks' max_weight must be strictly ascending");
        }
    }
    for (const Container& container : problem.containers) {
        if (problem.rateTables.empty()) {
            if (container.zone)
                throw std::invalid_argument("container '" + container.id + "': zone '" +
                                            *container.zone + "' without rate tables");
            continue;
        }
        const bool covered = std::any_of(
                problem.rateTables.begin(), problem.rateTables.end(),
                [&container](const RateTable& table) { return table.zone == container.zone; });
        if (!covered) {
            throw std::invalid_argument(
                    "container '" + container.id + "': " +
                    (container.zone ? "no rate table has zone '" + *container.zone + "'"
                                    : std::string("no zone, and no rate table without a zone")) +
                    ": add a rate table for it");
        }
    }
    for (const Item& item : problem.items) {
        for (const std::string& name : item.allowedContainers) {
            bool known = false;
            for (const Container& container : problem.containers) {
                known = known || container.id == name ||
                        std::find(container.tags.begin(), container.tags.end(), name) !=
                                container.tags.end();
            }
            if (!known) {
                throw std::invalid_argument("item '" + item.id + "': allowed_containers names '" +
                                            name + "', no container's id or tag");
            }
        }
    }
    std::vector<char> listed(problem.items.size(), 0);
    for (const Container& container : problem.containers) {
        for (int item : container.items) {
            if (item < 0 || item >= static_cast<int>(problem.items.size())) {
                throw std::invalid_argument("container '" + container.id +
                                            "': its list holds an item index out of range");
            }
            if (listed[static_cast<std::size_t>(item)]) {
                throw std::invalid_argument("item '" +
                                            problem.items[static_cast<std::size_t>(item)].id +
                                            "' is in more than one place of the loading lists");
            }
            listed[static_cast<std::size_t>(item)] = 1;
        }
    }
}

// The orientations the decoder may use for an item, in its order of
// preference among those that divide the free room equally well (decode in
// cl/score/calculation/packing.cpp): the lowest first (the largest base, which rests best
// and leaves the most to stand on), and of two equally low ones the one that
// reaches less far towards the door. `Upright` and `Fixed` keep the height as
// given.
void appendOrientations(const Item& item, std::vector<Orientation>& out) {
    const std::size_t first = out.size();
    const std::array<int, 3> side = {item.length, item.width, item.height};
    static constexpr int kPermutations[6][3] = {{0, 1, 2}, {1, 0, 2}, {0, 2, 1},
                                                {2, 0, 1}, {1, 2, 0}, {2, 1, 0}};
    const int count = item.rotations == Rotation::All       ? 6
                      : item.rotations == Rotation::Upright ? 2
                                                            : 1;
    for (int p = 0; p < count; ++p) {
        const Orientation candidate{side[static_cast<std::size_t>(kPermutations[p][0])],
                                    side[static_cast<std::size_t>(kPermutations[p][1])],
                                    side[static_cast<std::size_t>(kPermutations[p][2])]};
        bool known = false;
        for (std::size_t i = first; i < out.size(); ++i) {
            known = known || (out[i].length == candidate.length &&
                              out[i].width == candidate.width && out[i].height == candidate.height);
        }
        if (!known) out.push_back(candidate);
    }
    std::stable_sort(out.begin() + static_cast<std::ptrdiff_t>(first), out.end(),
                     [](const Orientation& a, const Orientation& b) {
                         if (a.height != b.height) return a.height < b.height;
                         return a.length < b.length;
                     });
}

// Per flagged group (all-or-none ones when `allOrNone`, else the
// single-container ones), how many of its items a container's list holds and
// how many of those found a place. Written apart from
// PlacedGroupConstraint::tally on purpose: this full recompute is what the
// incremental component is checked against.
void groupTally(const ContainerLoadingProblem& problem, const std::vector<int>& members,
                const Packing& packing, bool allOrNone, std::vector<detail::GroupTally>& out) {
    out.clear();
    const std::vector<char>& flags =
            allOrNone ? problem.groupAllOrNone : problem.groupSingleContainer;
    for (std::size_t position = 0; position < members.size(); ++position) {
        const int group = problem.groupOf[static_cast<std::size_t>(members[position])];
        if (group < 0 || !flags[static_cast<std::size_t>(group)]) continue;
        auto found = std::find_if(out.begin(), out.end(), [group](const detail::GroupTally& t) {
            return t.group == group;
        });
        if (found == out.end()) {
            out.push_back({group, 0, 0});
            found = out.end() - 1;
        }
        ++found->listed;
        if (packing.boxOf[position] >= 0) ++found->placed;
    }
}

}  // namespace

Score ConstraintTotals::toScore() const {
    const double hard =
            UnplacedItemCost::kDefaultWeight * static_cast<double>(unplacedItemCost) +
            ContainerWeightCost::kDefaultWeight * static_cast<double>(containerWeightCost) +
            StackingLoadCost::kDefaultWeight * static_cast<double>(stackingLoadCost) +
            StackingRuleCost::kDefaultWeight * static_cast<double>(stackingRuleCost) +
            UnloadingOrderCost::kDefaultWeight * static_cast<double>(unloadingOrderCost) +
            StopZoneCost::kDefaultWeight * static_cast<double>(stopZoneCost) +
            BalanceLimitCost::kDefaultWeight * static_cast<double>(balanceLimitCost) +
            SegregationCost::kDefaultWeight * static_cast<double>(segregationCost) +
            AxleLoadCost::kDefaultWeight * static_cast<double>(axleLoadCost) +
            IncompleteGroupCost::kDefaultWeight * static_cast<double>(incompleteGroupCost) +
            SingleContainerCost::kDefaultWeight * static_cast<double>(singleContainerCost);
    const double soft = UsedContainerCost::kDefaultWeight * usedContainerCost +
                        OptionalItemCost::kDefaultWeight * static_cast<double>(optionalItemCost) +
                        GroupSplitCost::kDefaultWeight * static_cast<double>(groupSplitCost) +
                        UsedLengthCost::kDefaultWeight * static_cast<double>(usedLengthCost) +
                        LoadBalanceCost::kDefaultWeight * static_cast<double>(loadBalanceCost) +
                        ShippingCost::kDefaultWeight * shippingCost;
    return {-static_cast<std::int64_t>(std::llround(hard)), -soft};
}

void ScoreCalculator::prepare(ContainerLoadingProblem& problem) {
    validate(problem);
    const std::size_t count = problem.items.size();
    problem.orientations.clear();
    problem.orientationStart.assign(1, 0);
    problem.smallestSide.resize(count);
    problem.groupOf.assign(count, -1);
    problem.groupCount = 0;
    problem.anyLoadLimit = false;
    problem.anyUnloadOrder = false;
    problem.anyLayerLimit = false;
    problem.anyOptional = false;
    problem.anyPriority = false;
    for (Container& container : problem.containers) {
        container.fillHeight = container.maxStackHeight
                                       ? std::min(*container.maxStackHeight, container.height)
                                       : container.height;
        const std::int64_t volume = container.volume();
        container.dimWeight = container.dimDivisor
                                      ? volume / *container.dimDivisor +
                                                (volume % *container.dimDivisor != 0 ? 1 : 0)
                                      : 0;
        container.rateTable = -1;
        for (std::size_t t = 0; t < problem.rateTables.size(); ++t) {
            if (problem.rateTables[t].zone == container.zone) {
                container.rateTable = static_cast<int>(t);  // one per zone (validate)
                break;
            }
        }
    }
    // The stack groups the rules name, numbered densely; an item's group that
    // no rule names is -1, as no group.
    std::unordered_map<std::string, int> stackGroups;
    for (const StackingRule& rule : problem.stackingRules) {
        for (const std::string* name : {&rule.top, &rule.bottom})
            stackGroups.try_emplace(*name, static_cast<int>(stackGroups.size()));
    }
    problem.stackGroupCount = static_cast<int>(stackGroups.size());
    problem.forbidden.assign(static_cast<std::size_t>(problem.stackGroupCount) *
                                     static_cast<std::size_t>(problem.stackGroupCount),
                             0);
    for (const StackingRule& rule : problem.stackingRules) {
        problem.forbidden[static_cast<std::size_t>(stackGroups.at(rule.top)) *
                                  static_cast<std::size_t>(problem.stackGroupCount) +
                          static_cast<std::size_t>(stackGroups.at(rule.bottom))] = 1;
    }
    problem.stackGroupOf.assign(count, -1);
    problem.anyStackRule = false;
    std::unordered_map<int, int> zones;
    for (std::size_t z = 0; z < problem.stopZones.size(); ++z)
        zones.emplace(problem.stopZones[z].unloadOrder, static_cast<int>(z));
    problem.zoneOf.assign(count, -1);
    problem.anyStopZone = false;
    std::unordered_map<std::string, int> groups;
    for (std::size_t i = 0; i < count; ++i) {
        const Item& item = problem.items[i];
        appendOrientations(item, problem.orientations);
        problem.orientationStart.push_back(static_cast<int>(problem.orientations.size()));
        problem.smallestSide[i] = std::min({item.length, item.width, item.height});
        if (item.group) {
            const auto [at, added] = groups.try_emplace(*item.group, problem.groupCount);
            if (added) ++problem.groupCount;
            problem.groupOf[i] = at->second;
        }
        problem.anyLoadLimit = problem.anyLoadLimit || item.maxLoadOnTop.has_value();
        problem.anyUnloadOrder = problem.anyUnloadOrder || item.unloadOrder.has_value();
        problem.anyLayerLimit = problem.anyLayerLimit || item.maxStackLayers.has_value();
        problem.anyOptional = problem.anyOptional || item.optional;
        problem.anyPriority = problem.anyPriority || item.priority != 1;
        if (item.unloadOrder) {
            const auto found = zones.find(*item.unloadOrder);
            if (found != zones.end()) {
                problem.zoneOf[i] = found->second;
                problem.anyStopZone = true;
            }
        }
        if (item.stackGroup && problem.stackGroupCount > 0) {
            const auto found = stackGroups.find(*item.stackGroup);
            if (found != stackGroups.end()) {
                problem.stackGroupOf[i] = found->second;
                problem.anyStackRule = true;
            }
        }
    }
    // Where each item may go.
    problem.allowedIn.clear();
    const std::size_t containerCount = problem.containers.size();
    for (std::size_t i = 0; i < count; ++i) {
        const Item& item = problem.items[i];
        if (item.allowedContainers.empty()) continue;
        if (problem.allowedIn.empty()) problem.allowedIn.assign(count * containerCount, 1);
        for (std::size_t c = 0; c < containerCount; ++c) {
            const Container& container = problem.containers[c];
            bool allowed = false;
            for (const std::string& name : item.allowedContainers) {
                allowed = allowed || container.id == name ||
                          std::find(container.tags.begin(), container.tags.end(), name) !=
                                  container.tags.end();
            }
            problem.allowedIn[i * containerCount + c] = allowed ? 1 : 0;
        }
    }
    // A container's billed weight may not pass the top break of its rate
    // table: not its dimensional weight, nor the heaviest load it can hold
    // within its max_weight (the items allowed in it, all of them at most)
    // plus its tare.
    for (std::size_t c = 0; c < containerCount; ++c) {
        const Container& container = problem.containers[c];
        if (container.rateTable < 0) continue;
        std::int64_t load = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (problem.allowed(static_cast<int>(i), static_cast<int>(c)))
                load += problem.items[i].weight;
        }
        if (container.maxWeight) load = std::min(load, *container.maxWeight);
        const std::int64_t top = problem.rateTables[static_cast<std::size_t>(container.rateTable)]
                                         .breaks.back()
                                         .maxWeight;
        const std::int64_t tare = container.tareWeight.value_or(0);
        if (container.dimWeight > top) {
            throw std::invalid_argument("container '" + container.id +
                                        "': its dimensional weight " +
                                        std::to_string(container.dimWeight) +
                                        " is above the top break of its rate table (" +
                                        std::to_string(top) + "): extend the table");
        }
        if (load + tare > top) {
            throw std::invalid_argument(
                    "container '" + container.id + "': it can bill " + std::to_string(load + tare) +
                    ", above the top break of its rate table (" + std::to_string(top) +
                    "): give it a max_weight of at most " +
                    std::to_string(std::max<std::int64_t>(top - tare, 0)) + " or extend the table");
        }
    }
    // The segregation classes the rules name, and what each pair keeps.
    std::unordered_map<std::string, int> classes;
    for (const SegregationRule& rule : problem.segregationRules) {
        for (const std::string* name : {&rule.a, &rule.b})
            classes.try_emplace(*name, static_cast<int>(classes.size()));
    }
    problem.segregationClassCount = static_cast<int>(classes.size());
    const auto classCount = static_cast<std::size_t>(problem.segregationClassCount);
    problem.apart.assign(classCount * classCount, 0);
    problem.anyApartDistance = false;
    for (const SegregationRule& rule : problem.segregationRules) {
        const auto a = static_cast<std::size_t>(classes.at(rule.a));
        const auto b = static_cast<std::size_t>(classes.at(rule.b));
        // Not in one container outweighs any distance; of two distances the larger holds.
        int& keep = problem.apart[a * classCount + b];
        const int wanted = rule.minDistance ? *rule.minDistance : -1;
        keep = (keep == -1 || wanted == -1) ? -1 : std::max(keep, wanted);
        problem.apart[b * classCount + a] = keep;
    }
    problem.segregationOf.assign(count, -1);
    problem.anySegregation = false;
    for (std::size_t i = 0; i < count && classCount > 0; ++i) {
        const auto& name = problem.items[i].segregationClass;
        if (!name) continue;
        const auto found = classes.find(*name);
        if (found == classes.end()) continue;
        problem.segregationOf[i] = found->second;
        problem.anySegregation = true;
    }
    problem.keepsDistance.assign(classCount, 0);
    for (std::size_t a = 0; a < classCount; ++a) {
        for (std::size_t b = 0; b < classCount; ++b) {
            if (problem.apart[a * classCount + b] > 0) {
                problem.keepsDistance[a] = 1;
                problem.anyApartDistance = true;
            }
        }
    }
    problem.groupAllOrNone.assign(static_cast<std::size_t>(problem.groupCount), 0);
    problem.groupSingleContainer.assign(static_cast<std::size_t>(problem.groupCount), 0);
    problem.anyAllOrNone = false;
    problem.anySingleContainer = false;
    for (const GroupRule& rule : problem.groupRules) {
        const auto g = static_cast<std::size_t>(groups.at(rule.id));
        problem.groupAllOrNone[g] = rule.allOrNone ? 1 : 0;
        problem.groupSingleContainer[g] = rule.singleContainer ? 1 : 0;
        problem.anyAllOrNone = problem.anyAllOrNone || rule.allOrNone;
        problem.anySingleContainer = problem.anySingleContainer || rule.singleContainer;
    }
}

void ScoreCalculator::updateDerived(ContainerLoadingProblem& problem) {
    for (Item& item : problem.items) {
        item.container = -1;
        item.sequence = -1;
        item.x = item.y = item.z = 0;
        item.placedLength = item.placedWidth = item.placedHeight = 0;
    }
    Packing packing;
    for (std::size_t c = 0; c < problem.containers.size(); ++c) {
        Container& container = problem.containers[c];
        decode(problem, static_cast<int>(c), container.items, packing);
        container.placedItems.clear();
        container.unplacedItems.clear();
        for (std::size_t position = 0; position < container.items.size(); ++position) {
            if (packing.boxOf[position] < 0)
                container.unplacedItems.push_back(container.items[position]);
        }
        for (const Box& box : packing.boxes) {
            Item& item = problem.items[static_cast<std::size_t>(box.item)];
            item.container = static_cast<int>(c);
            item.sequence = static_cast<int>(container.placedItems.size());
            item.x = box.x;
            item.y = box.y;
            item.z = box.z;
            item.placedLength = box.length;
            item.placedWidth = box.width;
            item.placedHeight = box.height;
            container.placedItems.push_back(box.item);
        }
        container.loadedWeight = packing.loadedWeight;
        container.loadedVolume = packing.loadedVolume;
        container.usedLength = packing.usedLength;
        axleStages(problem, static_cast<int>(c), packing, container.axleLoads);
        unloadingPairs(problem, packing, container.unloadingViolations);
        const bool used = !packing.boxes.empty();
        container.billedWeight =
                used ? problem.billedWeight(static_cast<int>(c), packing.loadedWeight) : 0;
        container.shippingCost =
                used ? problem.shippingPrice(static_cast<int>(c), packing.loadedWeight) : 0.0;
    }
}

ConstraintTotals ScoreCalculator::calculateTotals(ContainerLoadingProblem& problem) {
    prepare(problem);
    ConstraintTotals totals;
    Packing packing;
    std::vector<std::vector<detail::GroupTally>> allOrNone(problem.containers.size());
    std::vector<std::vector<detail::GroupTally>> together(problem.containers.size());
    for (std::size_t c = 0; c < problem.containers.size(); ++c) {
        const Container& container = problem.containers[c];
        const int unit = static_cast<int>(c);
        if (container.items.empty()) continue;
        decode(problem, unit, container.items, packing);
        totals.containerWeightCost += ContainerWeightCost::excess(
                problem, unit, container.items, unplacedOptionalWeight(problem, packing));
        totals.unplacedItemCost += unplacedCost(problem, packing);
        totals.optionalItemCost += optionalCost(problem, packing);
        if (problem.anyAllOrNone) groupTally(problem, container.items, packing, true, allOrNone[c]);
        if (problem.anySingleContainer)
            groupTally(problem, container.items, packing, false, together[c]);
        totals.stackingLoadCost += stackingExcess(problem, packing);
        totals.stackingRuleCost += stackingViolations(problem, packing);
        totals.unloadingOrderCost += unloadingBlocks(problem, packing);
        totals.stopZoneCost += zoneCrossings(problem, unit, packing);
        totals.balanceLimitCost += balanceExcess(problem, unit, packing);
        totals.segregationCost += segregationPairs(problem, packing);
        totals.axleLoadCost += axleExcess(problem, unit, packing);
        if (!packing.boxes.empty()) totals.usedContainerCost += container.cost;
        totals.usedLengthCost += packing.usedLength;
        totals.loadBalanceCost += balancePerMille(problem, unit, packing);
        if (!packing.boxes.empty())
            totals.shippingCost += problem.shippingPrice(unit, packing.loadedWeight);
    }
    totals.groupSplitCost = GroupSplitCost::splits(problem);
    // The group rules, from the tallies: all or none = min(placed, left out); one
    // container = the containers holding a placed item, beyond the first.
    const auto groups = static_cast<std::size_t>(problem.groupCount);
    std::vector<int> listed(groups, 0), placed(groups, 0), holders(groups, 0);
    for (const auto& unit : allOrNone) {
        for (const detail::GroupTally& tally : unit) {
            listed[static_cast<std::size_t>(tally.group)] += tally.listed;
            placed[static_cast<std::size_t>(tally.group)] += tally.placed;
        }
    }
    for (const auto& unit : together) {
        for (const detail::GroupTally& tally : unit)
            holders[static_cast<std::size_t>(tally.group)] += tally.placed > 0 ? 1 : 0;
    }
    for (std::size_t g = 0; g < groups; ++g) {
        if (problem.groupAllOrNone[g])
            totals.incompleteGroupCost += std::min(placed[g], listed[g] - placed[g]);
        if (problem.groupSingleContainer[g] && holders[g] > 1)
            totals.singleContainerCost += holders[g] - 1;
    }
    return totals;
}

Score ScoreCalculator::score(ContainerLoadingProblem& problem) {
    const ConstraintTotals totals = calculateTotals(problem);
    updateDerived(problem);
    problem.score = totals.toScore();
    return problem.score;
}

}  // namespace cl
