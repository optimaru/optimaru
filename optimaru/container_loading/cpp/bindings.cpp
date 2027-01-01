#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string / std::optional conversions

#include <cstdint>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "cl/constraints.hpp"
#include "cl/model/demo_data.hpp"
#include "cl/model/domain.hpp"
#include "cl/score/calculation/score_calculator.hpp"
#include "cl/solver.hpp"
#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// A build's own constraints (optimaru::python::ConstraintExtension). This repository has none.
#if __has_include("cl/ext/constraints.hpp")
#include "cl/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace cl;
namespace opy = optimaru::python;

namespace {

std::string quoted(const std::string& text) { return py::repr(py::str(text)).cast<std::string>(); }

std::string itemRepr(const Item& item) {
    return "Item(id=" + quoted(item.id) + ", length=" + std::to_string(item.length) +
           ", width=" + std::to_string(item.width) + ", height=" + std::to_string(item.height) +
           ", weight=" + std::to_string(item.weight) + ")";
}

std::string containerRepr(const Container& container) {
    return "Container(id=" + quoted(container.id) + ", length=" + std::to_string(container.length) +
           ", width=" + std::to_string(container.width) +
           ", height=" + std::to_string(container.height) +
           ", items=" + std::to_string(container.items.size()) + ")";
}

std::vector<StackingRule> toRules(const std::vector<std::pair<std::string, std::string>>& rules) {
    std::vector<StackingRule> out;
    for (const auto& [top, bottom] : rules) out.push_back({top, bottom});
    return out;
}

using GroupRuleTuple = std::tuple<std::string, bool, bool>;

std::vector<GroupRule> toGroupRules(const std::vector<GroupRuleTuple>& rules) {
    std::vector<GroupRule> out;
    for (const auto& [id, allOrNone, singleContainer] : rules)
        out.push_back({id, allOrNone, singleContainer});
    return out;
}

using AxleTuple = std::tuple<std::string, int, std::int64_t, std::optional<std::int64_t>>;

std::vector<AxleGroup> toAxles(const std::vector<AxleTuple>& axles) {
    std::vector<AxleGroup> out;
    for (const auto& [id, position, maxLoad, emptyLoad] : axles)
        out.push_back({id, position, maxLoad, emptyLoad});
    return out;
}

using SegregationTuple = std::tuple<std::string, std::string, std::optional<int>>;

std::vector<SegregationRule> toSegregationRules(const std::vector<SegregationTuple>& rules) {
    std::vector<SegregationRule> out;
    for (const auto& [a, b, distance] : rules) out.push_back({a, b, distance});
    return out;
}

std::string rateTableRepr(const RateTable& table) {
    std::string text =
            "RateTable(zone=" + (table.zone ? quoted(*table.zone) : "None") + ", breaks=[";
    for (std::size_t i = 0; i < table.breaks.size(); ++i) {
        text += (i > 0 ? ", " : "") + std::string("RateBreak(max_weight=") +
                std::to_string(table.breaks[i].maxWeight) +
                ", price=" + py::repr(py::float_(table.breaks[i].price)).cast<std::string>() + ")";
    }
    return text + "])";
}

std::vector<StopZone> toZones(const std::vector<std::pair<int, int>>& zones) {
    std::vector<StopZone> out;
    for (const auto& [order, length] : zones) out.push_back({order, length});
    return out;
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Container loading: the compiled engine module.";

    opy::bind_score<Score>(m);

    py::enum_<Rotation>(m, "Rotation", py::module_local())
            .value("ALL", Rotation::All)
            .value("UPRIGHT", Rotation::Upright)
            .value("FIXED", Rotation::Fixed);

    py::class_<Item>(m, "Item", py::module_local())
            .def(py::init([](std::string id, int length, int width, int height, std::int64_t weight,
                             Rotation rotations, std::optional<std::int64_t> maxLoadOnTop,
                             std::optional<int> unloadOrder, std::optional<std::string> group,
                             bool bottomOnly, std::optional<int> maxStackLayers,
                             std::optional<std::string> stackGroup, int priority, bool optional,
                             std::vector<std::string> allowedContainers,
                             std::optional<std::string> segregationClass, bool manualUnload) {
                     Item item;
                     item.id = std::move(id);
                     item.length = length;
                     item.width = width;
                     item.height = height;
                     item.weight = weight;
                     item.rotations = rotations;
                     item.maxLoadOnTop = maxLoadOnTop;
                     item.unloadOrder = unloadOrder;
                     item.group = std::move(group);
                     item.bottomOnly = bottomOnly;
                     item.maxStackLayers = maxStackLayers;
                     item.stackGroup = std::move(stackGroup);
                     item.priority = priority;
                     item.optional = optional;
                     item.allowedContainers = std::move(allowedContainers);
                     item.segregationClass = std::move(segregationClass);
                     item.manualUnload = manualUnload;
                     return item;
                 }),
                 py::arg("id"), py::arg("length"), py::arg("width"), py::arg("height"),
                 py::arg("weight") = 0, py::arg("rotations") = Rotation::All,
                 py::arg("max_load_on_top") = py::none(), py::arg("unload_order") = py::none(),
                 py::arg("group") = py::none(), py::arg("bottom_only") = false,
                 py::arg("max_stack_layers") = py::none(), py::arg("stack_group") = py::none(),
                 py::arg("priority") = 1, py::arg("optional") = false,
                 py::arg("allowed_containers") = std::vector<std::string>{},
                 py::arg("segregation_class") = py::none(), py::arg("manual_unload") = false)
            .def_readwrite("id", &Item::id)
            .def_readwrite("length", &Item::length)
            .def_readwrite("width", &Item::width)
            .def_readwrite("height", &Item::height)
            .def_readwrite("weight", &Item::weight)
            .def_readwrite("rotations", &Item::rotations)
            .def_readwrite("max_load_on_top", &Item::maxLoadOnTop)
            .def_readwrite("unload_order", &Item::unloadOrder)
            .def_readwrite("group", &Item::group)
            .def_readwrite("bottom_only", &Item::bottomOnly)
            .def_readwrite("max_stack_layers", &Item::maxStackLayers)
            .def_readwrite("stack_group", &Item::stackGroup)
            .def_readwrite("priority", &Item::priority)
            .def_readwrite("optional", &Item::optional)
            .def_readwrite("allowed_containers", &Item::allowedContainers)
            .def_readwrite("segregation_class", &Item::segregationClass)
            .def_readwrite("manual_unload", &Item::manualUnload)
            .def_readonly("container", &Item::container)
            .def_readonly("sequence", &Item::sequence)
            .def_readonly("x", &Item::x)
            .def_readonly("y", &Item::y)
            .def_readonly("z", &Item::z)
            .def_readonly("placed_length", &Item::placedLength)
            .def_readonly("placed_width", &Item::placedWidth)
            .def_readonly("placed_height", &Item::placedHeight)
            .def("is_placed", &Item::isPlaced)
            .def("__repr__", &itemRepr);

    py::class_<Container>(m, "Container", py::module_local())
            .def(py::init([](std::string id, int length, int width, int height,
                             std::optional<std::int64_t> maxWeight, double cost,
                             std::vector<int> items, std::optional<int> maxStackHeight,
                             std::optional<double> maxOffsetLength,
                             std::optional<double> maxOffsetWidth, std::vector<std::string> tags,
                             std::optional<std::int64_t> tareWeight,
                             const std::vector<AxleTuple>& axleGroups,
                             std::optional<std::int64_t> dimDivisor,
                             std::optional<std::string> zone) {
                     Container container;
                     container.id = std::move(id);
                     container.length = length;
                     container.width = width;
                     container.height = height;
                     container.maxWeight = maxWeight;
                     container.cost = cost;
                     container.items = std::move(items);
                     container.maxStackHeight = maxStackHeight;
                     container.maxOffsetLength = maxOffsetLength;
                     container.maxOffsetWidth = maxOffsetWidth;
                     container.tags = std::move(tags);
                     container.tareWeight = tareWeight;
                     container.axleGroups = toAxles(axleGroups);
                     container.dimDivisor = dimDivisor;
                     container.zone = std::move(zone);
                     return container;
                 }),
                 py::arg("id"), py::arg("length"), py::arg("width"), py::arg("height"),
                 py::arg("max_weight") = py::none(), py::arg("cost") = 1.0,
                 py::arg("items") = std::vector<int>{}, py::arg("max_stack_height") = py::none(),
                 py::arg("max_offset_length") = py::none(),
                 py::arg("max_offset_width") = py::none(),
                 py::arg("tags") = std::vector<std::string>{}, py::arg("tare_weight") = py::none(),
                 py::arg("axle_groups") = std::vector<AxleTuple>{},
                 py::arg("dim_divisor") = py::none(), py::arg("zone") = py::none())
            .def_readwrite("id", &Container::id)
            .def_readwrite("length", &Container::length)
            .def_readwrite("width", &Container::width)
            .def_readwrite("height", &Container::height)
            .def_readwrite("max_weight", &Container::maxWeight)
            .def_readwrite("cost", &Container::cost)
            .def_readwrite("max_stack_height", &Container::maxStackHeight)
            .def_readwrite("max_offset_length", &Container::maxOffsetLength)
            .def_readwrite("max_offset_width", &Container::maxOffsetWidth)
            .def_readwrite("tags", &Container::tags)
            .def_readwrite("tare_weight", &Container::tareWeight)
            .def_property(
                    "axle_groups",
                    [](const Container& container) {
                        std::vector<AxleTuple> axles;
                        for (const AxleGroup& axle : container.axleGroups)
                            axles.emplace_back(axle.id, axle.position, axle.maxLoad,
                                               axle.emptyLoad);
                        return axles;
                    },
                    [](Container& container, const std::vector<AxleTuple>& axles) {
                        container.axleGroups = toAxles(axles);
                    })
            .def_readwrite("dim_divisor", &Container::dimDivisor)
            .def_readwrite("zone", &Container::zone)
            .def_readwrite("items", &Container::items)
            .def_readonly("placed_items", &Container::placedItems)
            .def_readonly("unplaced_items", &Container::unplacedItems)
            .def_readonly("loaded_weight", &Container::loadedWeight)
            .def_readonly("loaded_volume", &Container::loadedVolume)
            .def_readonly("used_length", &Container::usedLength)
            .def_property_readonly(
                    "axle_loads",
                    [](const Container& container) {
                        std::vector<std::pair<std::optional<int>, std::vector<double>>> stages;
                        for (const AxleStage& stage : container.axleLoads)
                            stages.emplace_back(stage.afterStop, stage.loads);
                        return stages;
                    })
            .def_property_readonly("unloading_violations",
                                   [](const Container& container) {
                                       std::vector<std::tuple<int, int, std::string>> out;
                                       for (const auto& pair : container.unloadingViolations)
                                           out.emplace_back(pair.item, pair.blocks,
                                                            pair.top ? "top" : "door");
                                       return out;
                                   })
            .def_property_readonly("fill_ratio", &Container::fillRatio)
            .def_readonly("billed_weight", &Container::billedWeight)
            .def_readonly("shipping_cost", &Container::shippingCost)
            .def("__repr__", &containerRepr);

    py::class_<RateBreak>(m, "RateBreak", py::module_local())
            .def(py::init([](std::int64_t maxWeight, double price) {
                     return RateBreak{maxWeight, price};
                 }),
                 py::arg("max_weight"), py::arg("price"))
            .def_readwrite("max_weight", &RateBreak::maxWeight)
            .def_readwrite("price", &RateBreak::price)
            .def("__repr__", [](const RateBreak& rateBreak) {
                return "RateBreak(max_weight=" + std::to_string(rateBreak.maxWeight) +
                       ", price=" + py::repr(py::float_(rateBreak.price)).cast<std::string>() + ")";
            });

    py::class_<RateTable>(m, "RateTable", py::module_local())
            .def(py::init([](std::vector<RateBreak> breaks, std::optional<std::string> zone) {
                     RateTable table;
                     table.breaks = std::move(breaks);
                     table.zone = std::move(zone);
                     return table;
                 }),
                 py::arg("breaks"), py::arg("zone") = py::none())
            .def_readwrite("zone", &RateTable::zone)
            .def_readwrite("breaks", &RateTable::breaks)
            .def("__repr__", &rateTableRepr);

    py::class_<ContainerLoadingProblem>(m, "ContainerLoadingProblem", py::module_local())
            .def(py::init([](std::vector<Container> containers, std::vector<Item> items,
                             double minSupportRatio,
                             const std::vector<std::pair<std::string, std::string>>& rules,
                             const std::vector<GroupRuleTuple>& groupRules,
                             const std::vector<SegregationTuple>& segregationRules, int reachLength,
                             const std::vector<std::pair<int, int>>& zones,
                             std::vector<RateTable> rateTables) {
                     ContainerLoadingProblem problem;
                     problem.containers = std::move(containers);
                     problem.items = std::move(items);
                     problem.minSupportRatio = minSupportRatio;
                     problem.stackingRules = toRules(rules);
                     problem.groupRules = toGroupRules(groupRules);
                     problem.segregationRules = toSegregationRules(segregationRules);
                     problem.reachLength = reachLength;
                     problem.stopZones = toZones(zones);
                     problem.rateTables = std::move(rateTables);
                     ScoreCalculator::prepare(problem);  // refuses a bad problem here
                     return problem;
                 }),
                 py::arg("containers"), py::arg("items"), py::arg("min_support_ratio") = 0.8,
                 py::arg("stacking_rules") = std::vector<std::pair<std::string, std::string>>{},
                 py::arg("group_rules") = std::vector<GroupRuleTuple>{},
                 py::arg("segregation_rules") = std::vector<SegregationTuple>{},
                 py::arg("reach_length") = 0,
                 py::arg("stop_zones") = std::vector<std::pair<int, int>>{},
                 py::arg("rate_tables") = std::vector<RateTable>{})
            .def_property(
                    "containers",
                    [](const ContainerLoadingProblem& problem) { return problem.containers; },
                    [](ContainerLoadingProblem& problem, std::vector<Container> containers) {
                        problem.containers = std::move(containers);
                    })
            .def_property(
                    "items", [](const ContainerLoadingProblem& problem) { return problem.items; },
                    [](ContainerLoadingProblem& problem, std::vector<Item> items) {
                        problem.items = std::move(items);
                    })
            .def_readwrite("min_support_ratio", &ContainerLoadingProblem::minSupportRatio)
            .def_property(
                    "stacking_rules",
                    [](const ContainerLoadingProblem& problem) {
                        std::vector<std::pair<std::string, std::string>> rules;
                        for (const StackingRule& rule : problem.stackingRules)
                            rules.emplace_back(rule.top, rule.bottom);
                        return rules;
                    },
                    [](ContainerLoadingProblem& problem,
                       const std::vector<std::pair<std::string, std::string>>& rules) {
                        problem.stackingRules = toRules(rules);
                    })
            .def_property(
                    "group_rules",
                    [](const ContainerLoadingProblem& problem) {
                        std::vector<GroupRuleTuple> rules;
                        for (const GroupRule& rule : problem.groupRules)
                            rules.emplace_back(rule.id, rule.allOrNone, rule.singleContainer);
                        return rules;
                    },
                    [](ContainerLoadingProblem& problem, const std::vector<GroupRuleTuple>& rules) {
                        problem.groupRules = toGroupRules(rules);
                    })
            .def_property(
                    "segregation_rules",
                    [](const ContainerLoadingProblem& problem) {
                        std::vector<SegregationTuple> rules;
                        for (const SegregationRule& rule : problem.segregationRules)
                            rules.emplace_back(rule.a, rule.b, rule.minDistance);
                        return rules;
                    },
                    [](ContainerLoadingProblem& problem,
                       const std::vector<SegregationTuple>& rules) {
                        problem.segregationRules = toSegregationRules(rules);
                    })
            .def_readwrite("reach_length", &ContainerLoadingProblem::reachLength)
            .def_property(
                    "stop_zones",
                    [](const ContainerLoadingProblem& problem) {
                        std::vector<std::pair<int, int>> zones;
                        for (const StopZone& zone : problem.stopZones)
                            zones.emplace_back(zone.unloadOrder, zone.length);
                        return zones;
                    },
                    [](ContainerLoadingProblem& problem,
                       const std::vector<std::pair<int, int>>& zones) {
                        problem.stopZones = toZones(zones);
                    })
            .def_readwrite("rate_tables", &ContainerLoadingProblem::rateTables)
            .def_readonly("score", &ContainerLoadingProblem::score)
            .def("loading",
                 [](const ContainerLoadingProblem& problem) {
                     std::vector<std::vector<int>> lists;
                     for (const Container& container : problem.containers)
                         lists.push_back(container.items);
                     return lists;
                 })
            .def(
                    "set_loading",
                    [](ContainerLoadingProblem& problem,
                       const std::vector<std::vector<int>>& lists) {
                        if (lists.size() != problem.containers.size())
                            throw py::value_error("loading must hold one list per container");
                        std::vector<char> listed(problem.items.size(), 0);
                        for (const std::vector<int>& list : lists) {
                            for (int item : list) {
                                if (item < 0 || item >= static_cast<int>(problem.items.size()))
                                    throw py::value_error(
                                            "loading holds an item index out of range");
                                if (listed[static_cast<std::size_t>(item)])
                                    throw py::value_error("loading holds an item more than once");
                                listed[static_cast<std::size_t>(item)] = 1;
                            }
                        }
                        for (std::size_t c = 0; c < lists.size(); ++c)
                            problem.containers[c].items = lists[c];
                    },
                    py::arg("loading"))
            .def("containers_used", &ContainerLoadingProblem::containersUsed)
            .def("unplaced_items", [](const ContainerLoadingProblem& problem) {
                std::vector<int> unplaced;
                for (std::size_t i = 0; i < problem.items.size(); ++i) {
                    if (!problem.items[i].isPlaced()) unplaced.push_back(static_cast<int>(i));
                }
                return unplaced;
            });

    m.def(
            "calculate_score",
            [](ContainerLoadingProblem& problem) { return ScoreCalculator::score(problem); },
            py::arg("problem"),
            "Decode every container, write where each item stands and recompute the hard / soft "
            "score at the default weights (also stores problem.score).");

    m.def(
            "update_placements",
            [](ContainerLoadingProblem& problem) {
                ScoreCalculator::prepare(problem);
                ScoreCalculator::updateDerived(problem);
            },
            py::arg("problem"),
            "Decode every container and write where each item stands (the derived fields of the "
            "items and containers), leaving problem.score as it is.");

    m.def("generate_demo_data", &generateDemoData, py::arg("item_count") = 40,
          py::arg("container_count") = 4, py::arg("random_seed") = 37,
          "The demo pallets (deterministic for a given random_seed).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("construction.first_fit_decreasing",
                           &Solver::Config::first_fit_decreasing)
            .def_readwrite("custom_moves.empty_container", &Solver::Config::empty_container_moves)
            .def_property(
                    "custom_moves.empty_container_candidates",
                    [](const Solver::Config& c) { return c.empty_container_candidates; },
                    [](Solver::Config& c, int count) {
                        if (count <= 0)
                            throw py::value_error(
                                    "custom_moves.empty_container_candidates must be positive");
                        c.empty_container_candidates = count;
                    })
            .def_readwrite("custom_moves.repack", &Solver::Config::repack_moves)
            .def_readwrite("custom_moves.stop_order", &Solver::Config::stop_order_moves)
            .def_readwrite("custom_moves.switch_container", &Solver::Config::switch_container_moves)
            .def_readwrite("moves.relocate_weight", &Solver::Config::relocate_weight)
            .def_readwrite("moves.list_swap_weight", &Solver::Config::list_swap_weight)
            .def_readwrite("moves.two_opt_weight", &Solver::Config::two_opt_weight)
            .def_readwrite("moves.or_opt_weight", &Solver::Config::or_opt_weight)
            .def_readwrite("selection.nearby_size", &Solver::Config::nearby_size)
            .def_readwrite("selection.nearby_probability", &Solver::Config::nearby_probability);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<ContainerLoadingProblem&>(&Solver::solve),
                 py::arg("problem"), py::call_guard<py::gil_scoped_release>())
            // The same solve, scored by the constraints given
            // (optimaru.container_loading.constraints); None = the default set. A name may be
            // picked several times, each pick with its own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, ContainerLoadingProblem& problem,
                       const py::object& constraints) {
                        opy::solve_with_constraints(
                                solver, problem, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    opy::bind_constraints<ContainerLoadingProblem>(
            m, "problem", [] { return defaultConstraints(); }, &ScoreCalculator::prepare);

    opy::PlacementNames<ContainerLoadingProblem> names;
    names.noun = "item";
    names.element = [](const ContainerLoadingProblem& s, int i) {
        return py::cast(s.items[static_cast<std::size_t>(i)].id);
    };
    names.list = [](const ContainerLoadingProblem& s, int l) {
        return py::cast(s.containers[static_cast<std::size_t>(l)].id);
    };
    opy::bind_placement_analysis<ContainerLoadingProblem, Score>(
            m, "problem",
            opy::placement_objective<ContainerLoadingProblem>([] { return defaultConstraints(); },
                                                              &ScoreCalculator::prepare),
            names);
}
