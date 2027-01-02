// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_ASSEMBLY_HPP
#define OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_ASSEMBLY_HPP

#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/utils/type_list.hpp"

namespace optimaru {

// One row of a domain's constraint catalog, which `<pkg>.constraint_info()` reports: a constraint's
// registry name and the defaults it was constructed with.
struct ConstraintInfo {
    std::string name;  // the registry name ("facilityCapacityCost")
    Level default_level;
    double default_weight;  // in units of default_level
    bool level_flippable;
    bool reward;
    bool is_global;
    // Scored when the caller names no constraints: in the default assembly at a weight above 0.
    bool default_enabled = true;
};

// A cost function stated by name: start from a domain's default assembly and say only what differs.
//
//   DecomposedObjective calc;
//   defaultConstraints()                         // every default already in
//       .weight("facilitySetupCost", 4)          // ... only what you care about
//       .soft("facilityCapacityCost")
//       .drop("distanceFromFacilityCost")
//       .into(calc);
//   solver.solve(problem, calc);
//
// The names are those that constraint_totals() reports. A name that is not there throws, with the
// available names listed. into() moves the components into the objective and leaves the assembly
// empty.
//
// One name, several instances: the same constraint may be added more than once with different knobs
// (exponent 2 plus exponent 3, say); the instances add up. add() replaces, add_instance() /
// add_instances() / add_repeats() append. For a name held several times every by-name edit or
// lookup throws std::invalid_argument. Use the instance overloads, weight(name, instance, w) and so
// on, where `instance` counts from 0 in the order they were added (instance_count(name)), or
// drop_all(name). only() and contains() take a name with any number of instances.
//
// The Python constraint_costs() keys follow that order: instance 0 is "<name>", instance 1 is
// "<name>#2". So a name must not contain '#' (std::invalid_argument).
template <typename Solution>
class ConstraintAssembly {
public:
    using solution_type = Solution;
    using Unit = UnitConstraint<Solution>;
    using Global = GlobalConstraint<Solution>;

    // Every builder method has two forms:
    //   defaults().weight(...).into(calc);   // chain a temporary, spend it
    //   auto a = defaults().weight(...);     // ... or keep it in a variable
    // The second moves the assembly; its components are move-only.

    // Adds a constraint, REPLACING the one of the same name. Use add_instance() to count a cost
    // more than once. Throws when the name is held several times: drop_all(name) first.
    ConstraintAssembly& add(std::unique_ptr<Unit> constraint) & {
        constraint = checked_name(std::move(constraint));
        require_unambiguous(constraint->name);
        replace_or_append(units_, std::move(constraint));
        return *this;
    }
    ConstraintAssembly&& add(std::unique_ptr<Unit> constraint) && {
        add(std::move(constraint));
        return std::move(*this);
    }
    ConstraintAssembly& add(std::unique_ptr<Global> constraint) & {
        constraint = checked_name(std::move(constraint));
        require_unambiguous(constraint->name);
        replace_or_append(globals_, std::move(constraint));
        return *this;
    }
    ConstraintAssembly&& add(std::unique_ptr<Global> constraint) && {
        add(std::move(constraint));
        return std::move(*this);
    }
    template <typename C, typename... Args>
    ConstraintAssembly& emplace(Args&&... args) & {
        return add(std::make_unique<C>(std::forward<Args>(args)...));
    }
    template <typename C, typename... Args>
    ConstraintAssembly&& emplace(Args&&... args) && {
        add(std::make_unique<C>(std::forward<Args>(args)...));
        return std::move(*this);
    }

    // Appends another instance and keeps those already held ("One name, several instances" above).
    ConstraintAssembly& add_instance(std::unique_ptr<Unit> constraint) & {
        units_.push_back(checked_name(std::move(constraint)));
        return *this;
    }
    ConstraintAssembly&& add_instance(std::unique_ptr<Unit> constraint) && {
        add_instance(std::move(constraint));
        return std::move(*this);
    }
    ConstraintAssembly& add_instance(std::unique_ptr<Global> constraint) & {
        globals_.push_back(checked_name(std::move(constraint)));
        return *this;
    }
    ConstraintAssembly&& add_instance(std::unique_ptr<Global> constraint) && {
        add_instance(std::move(constraint));
        return std::move(*this);
    }
    template <typename C, typename... Args>
    ConstraintAssembly& emplace_instance(Args&&... args) & {
        return add_instance(std::make_unique<C>(std::forward<Args>(args)...));
    }
    template <typename C, typename... Args>
    ConstraintAssembly&& emplace_instance(Args&&... args) && {
        add_instance(std::make_unique<C>(std::forward<Args>(args)...));
        return std::move(*this);
    }
    // Appends every component of `other` as a further instance, in `other`'s order, and leaves
    // `other` empty.
    ConstraintAssembly& add_instances(ConstraintAssembly&& other) & {
        for (auto& constraint : other.units_) units_.push_back(std::move(constraint));
        for (auto& constraint : other.globals_) globals_.push_back(std::move(constraint));
        other.units_.clear();
        other.globals_.clear();
        return *this;
    }
    ConstraintAssembly&& add_instances(ConstraintAssembly&& other) && {
        add_instances(std::move(other));
        return std::move(*this);
    }
    // add_instances() for components built exactly like the first instance of their name, with only
    // their knobs re-stated. They are marked ConstraintMetadata::repeats_first, and the objective
    // then computes a unit constraint's raw cost once for all of them; the score is the same.
    // Throws for a name this assembly does not hold yet.
    ConstraintAssembly& add_repeats(ConstraintAssembly&& other) & {
        for (const auto& constraint : other.units_) require_held(constraint->name);
        for (const auto& constraint : other.globals_) require_held(constraint->name);
        // Unit constraints only: globals share nothing.
        for (auto& constraint : other.units_) constraint->repeats_first = true;
        return add_instances(std::move(other));
    }
    ConstraintAssembly&& add_repeats(ConstraintAssembly&& other) && {
        add_repeats(std::move(other));
        return std::move(*this);
    }

    // Adjusting the knobs. Every setter throws std::invalid_argument for a bad value (ValueError in
    // Python); the rules are in ConstraintMetadata::set_weight/set_level/set_exponent:
    //   weight    finite and >= 0, in units of the constraint's level
    //   exponent  finite and > 0
    //   offset    finite (any sign)
    //   clip      any bool
    //   level     a reward can never be Hard; a constraint whose level_flippable is false keeps
    //              its level
    // The rule that spans several knobs (python::check_literal_offset) is checked at reset, so the
    // setters may come in any order.
    //
    // Each has a by-name form for a name held once, and an instance form `(name, instance, value)`.

    ConstraintAssembly& weight(const std::string& name, double weight) & {
        require(name).set_weight(weight);
        return *this;
    }
    ConstraintAssembly&& weight(const std::string& name, double weight) && {
        this->weight(name, weight);  // the parameter shadows the method name
        return std::move(*this);
    }
    ConstraintAssembly& weight(const std::string& name, std::size_t instance, double weight) & {
        require(name, instance).set_weight(weight);
        return *this;
    }
    ConstraintAssembly&& weight(const std::string& name, std::size_t instance, double weight) && {
        this->weight(name, instance, weight);
        return std::move(*this);
    }
    // Any level. Medium needs a medium fold of the domain, or the objective throws at reset.
    ConstraintAssembly& level(const std::string& name, Level level) & {
        require(name).set_level(level);
        return *this;
    }
    ConstraintAssembly&& level(const std::string& name, Level level) && {
        this->level(name, level);  // the parameter shadows the method
        return std::move(*this);
    }
    ConstraintAssembly& level(const std::string& name, std::size_t instance, Level level) & {
        require(name, instance).set_level(level);
        return *this;
    }
    ConstraintAssembly&& level(const std::string& name, std::size_t instance, Level level) && {
        this->level(name, instance, level);
        return std::move(*this);
    }
    // Throws for a reward and for a non-flippable soft constraint. The weight stays as it is.
    ConstraintAssembly& hard(const std::string& name) & { return level(name, Level::Hard); }
    ConstraintAssembly&& hard(const std::string& name) && {
        hard(name);
        return std::move(*this);
    }
    ConstraintAssembly& hard(const std::string& name, std::size_t instance) & {
        return level(name, instance, Level::Hard);
    }
    ConstraintAssembly&& hard(const std::string& name, std::size_t instance) && {
        hard(name, instance);
        return std::move(*this);
    }
    // Throws for a non-flippable hard constraint.
    ConstraintAssembly& soft(const std::string& name) & { return level(name, Level::Soft); }
    ConstraintAssembly&& soft(const std::string& name) && {
        soft(name);
        return std::move(*this);
    }
    ConstraintAssembly& soft(const std::string& name, std::size_t instance) & {
        return level(name, instance, Level::Soft);
    }
    ConstraintAssembly&& soft(const std::string& name, std::size_t instance) && {
        soft(name, instance);
        return std::move(*this);
    }
    // Sign-preserving power: per unit before the weight, or on a global's single total. 2 makes
    // concentrated violations disproportionately expensive.
    ConstraintAssembly& exponent(const std::string& name, double exponent) & {
        require(name).set_exponent(exponent);
        return *this;
    }
    ConstraintAssembly&& exponent(const std::string& name, double exponent) && {
        this->exponent(name, exponent);  // the parameter shadows the method
        return std::move(*this);
    }
    ConstraintAssembly& exponent(const std::string& name, std::size_t instance, double exponent) & {
        require(name, instance).set_exponent(exponent);
        return *this;
    }
    ConstraintAssembly&& exponent(const std::string& name, std::size_t instance,
                                  double exponent) && {
        this->exponent(name, instance, exponent);
        return std::move(*this);
    }
    // The offset and clip knobs; shape_cost (cost_shaping.hpp) has the formula.
    ConstraintAssembly& offset(const std::string& name, double offset) & {
        require(name).set_offset(offset);
        return *this;
    }
    ConstraintAssembly&& offset(const std::string& name, double offset) && {
        this->offset(name, offset);  // the parameter shadows the method
        return std::move(*this);
    }
    ConstraintAssembly& offset(const std::string& name, std::size_t instance, double offset) & {
        require(name, instance).set_offset(offset);
        return *this;
    }
    ConstraintAssembly&& offset(const std::string& name, std::size_t instance, double offset) && {
        this->offset(name, instance, offset);
        return std::move(*this);
    }
    ConstraintAssembly& clip(const std::string& name, bool clip) & {
        require(name).set_clip(clip);
        return *this;
    }
    ConstraintAssembly&& clip(const std::string& name, bool clip) && {
        this->clip(name, clip);  // the parameter shadows the method
        return std::move(*this);
    }
    ConstraintAssembly& clip(const std::string& name, std::size_t instance, bool clip) & {
        require(name, instance).set_clip(clip);
        return *this;
    }
    ConstraintAssembly&& clip(const std::string& name, std::size_t instance, bool clip) && {
        this->clip(name, instance, clip);
        return std::move(*this);
    }

    // Removes a constraint. Throws when it is not there or held several times.
    ConstraintAssembly& drop(const std::string& name) & {
        require(name);
        erase_instance(name, 0);
        return *this;
    }
    ConstraintAssembly&& drop(const std::string& name) && {
        drop(name);
        return std::move(*this);
    }
    // Removes one instance; the ones after it move up by one.
    ConstraintAssembly& drop(const std::string& name, std::size_t instance) & {
        require(name, instance);
        erase_instance(name, instance);
        return *this;
    }
    ConstraintAssembly&& drop(const std::string& name, std::size_t instance) && {
        drop(name, instance);
        return std::move(*this);
    }
    // Removes every instance of a name. Throws when there is none.
    ConstraintAssembly& drop_all(const std::string& name) & {
        if (instance_count(name) == 0) throw_missing(name);
        erase_all(units_, name);
        erase_all(globals_, name);
        return *this;
    }
    ConstraintAssembly&& drop_all(const std::string& name) && {
        drop_all(name);
        return std::move(*this);
    }

    // Keeps ONLY the named constraints. Throws on a name the assembly does not hold.
    ConstraintAssembly& only(std::initializer_list<std::string> names) & {
        only_impl(names);
        return *this;
    }
    ConstraintAssembly&& only(std::initializer_list<std::string> names) && {
        only(names);
        return std::move(*this);
    }
    // Same, for a list decided at runtime.
    ConstraintAssembly& only(const std::vector<std::string>& names) & {
        only_impl(names);
        return *this;
    }
    ConstraintAssembly&& only(const std::vector<std::string>& names) && {
        only(names);
        return std::move(*this);
    }

    bool contains(const std::string& name) const { return instance_count(name) > 0; }
    // How many instances of a name the assembly holds (0 = none).
    std::size_t instance_count(const std::string& name) const {
        return count_in(units_, name) + count_in(globals_, name);
    }
    std::vector<std::string> names() const {
        std::vector<std::string> all;
        all.reserve(units_.size() + globals_.size());
        for (const auto& constraint : units_) all.push_back(constraint->name);
        for (const auto& constraint : globals_) all.push_back(constraint->name);
        return all;
    }
    std::size_t size() const { return units_.size() + globals_.size(); }
    bool empty() const { return size() == 0; }

    // The metadata of one component, or nullptr. Read-only: edit through the setters above. The
    // by-name form throws for a name held several times.
    const ConstraintMetadata* find(const std::string& name) const {
        require_unambiguous(name);
        return find(name, 0);
    }
    const ConstraintMetadata* find(const std::string& name, std::size_t instance) const {
        return nth(name, instance);
    }

    // The catalog rows of this assembly, units first, then globals. default_enabled = weight > 0.
    // Read off a domain's default assembly, so every default is stated in one place: the
    // component's constructor.
    std::vector<ConstraintInfo> info() const {
        std::vector<ConstraintInfo> rows;
        rows.reserve(size());
        for (const auto& c : units_) {
            rows.push_back({c->name, c->level, c->weight, c->level_flippable, c->reward, false,
                            c->weight > 0.0});
        }
        for (const auto& c : globals_) {
            rows.push_back({c->name, c->level, c->weight, c->level_flippable, c->reward, true,
                            c->weight > 0.0});
        }
        return rows;
    }

    // Moves the components into `objective` and leaves this assembly empty.
    void into(DecomposedObjective<Solution>& objective) {
        for (auto& constraint : units_) objective.add(std::move(constraint));
        for (auto& constraint : globals_) objective.add(std::move(constraint));
        units_.clear();
        globals_.clear();
    }

private:
    // '#' separates a name from its instance number in the constraint_costs() keys.
    template <typename Pointer>
    static Pointer checked_name(Pointer constraint) {
        if (constraint->name.find('#') != std::string::npos) {
            throw std::invalid_argument("Constraint '" + constraint->name +
                                        "': a name must not contain '#', which keys repeated "
                                        "instances (\"<name>#<k>\")");
        }
        return constraint;
    }

    template <typename Vector, typename Pointer>
    static void replace_or_append(Vector& vector, Pointer constraint) {
        for (auto& existing : vector) {
            if (existing->name == constraint->name) {
                existing = std::move(constraint);
                return;
            }
        }
        vector.push_back(std::move(constraint));
    }

    template <typename Vector>
    static std::size_t count_in(const Vector& vector, const std::string& name) {
        std::size_t count = 0;
        for (const auto& constraint : vector) count += constraint->name == name ? 1 : 0;
        return count;
    }

    // The `instance`-th component of a name in one vector, or nullptr. `instance` is reduced by the
    // matches passed, so that the caller carries it on from the units to the globals.
    template <typename Vector>
    static auto nth_in(const Vector& vector, const std::string& name, std::size_t& instance) ->
            typename Vector::value_type::element_type* {
        for (const auto& constraint : vector) {
            if (constraint->name != name) continue;
            if (instance == 0) return constraint.get();
            --instance;
        }
        return nullptr;
    }

    // The metadata of the `instance`-th component of a name (units before globals), or nullptr.
    ConstraintMetadata* nth(const std::string& name, std::size_t instance) const {
        if (Unit* unit = nth_in(units_, name, instance)) return unit;
        if (Global* global = nth_in(globals_, name, instance)) return global;
        return nullptr;
    }

    template <typename Vector>
    static bool erase_nth(Vector& vector, const std::string& name, std::size_t& instance) {
        for (auto it = vector.begin(); it != vector.end(); ++it) {
            if ((*it)->name != name) continue;
            if (instance == 0) {
                vector.erase(it);
                return true;
            }
            --instance;
        }
        return false;
    }

    // Removes the `instance`-th component of a name; the caller has checked that it exists.
    void erase_instance(const std::string& name, std::size_t instance) {
        if (!erase_nth(units_, name, instance)) erase_nth(globals_, name, instance);
    }

    template <typename Vector>
    static void erase_all(Vector& vector, const std::string& name) {
        Vector kept;
        for (auto& constraint : vector) {
            if (constraint->name != name) kept.push_back(std::move(constraint));
        }
        vector = std::move(kept);
    }

    template <typename Vector, typename Names>
    static void keep_only(Vector& vector, const Names& names) {
        Vector kept;
        for (auto& constraint : vector) {
            for (const std::string& name : names) {
                if (constraint->name == name) {
                    kept.push_back(std::move(constraint));
                    break;
                }
            }
        }
        vector = std::move(kept);
    }

    template <typename Names>
    void only_impl(const Names& names) {
        for (const std::string& name : names) {
            if (!contains(name)) throw_missing(name);
        }
        keep_only(units_, names);
        keep_only(globals_, names);
    }

    [[noreturn]] void throw_missing(const std::string& name) const {
        throw std::invalid_argument("Constraint '" + name + "' is not in this assembly; it holds " +
                                    name_list());
    }

    void require_held(const std::string& name) const {
        if (instance_count(name) == 0) throw_missing(name);
    }

    // A by-name edit or lookup needs a name the assembly holds at most once.
    void require_unambiguous(const std::string& name) const {
        const std::size_t count = instance_count(name);
        if (count > 1) {
            throw std::invalid_argument(
                    "Constraint '" + name + "' has " + std::to_string(count) +
                    " instances in this assembly, so its name alone does not say which one; "
                    "pass the instance (0 to " +
                    std::to_string(count - 1) + ") or use drop_all()");
        }
    }

    // The metadata of a name held once. Throws, with the available names, when it is missing or
    // held several times.
    ConstraintMetadata& require(const std::string& name) {
        require_unambiguous(name);
        if (ConstraintMetadata* constraint = nth(name, 0)) return *constraint;
        throw_missing(name);
    }

    // The metadata of one instance. Throws when it does not exist.
    ConstraintMetadata& require(const std::string& name, std::size_t instance) {
        if (ConstraintMetadata* constraint = nth(name, instance)) return *constraint;
        const std::size_t count = instance_count(name);
        if (count == 0) throw_missing(name);
        throw std::invalid_argument("Constraint '" + name + "' has " + std::to_string(count) +
                                    (count == 1 ? " instance" : " instances") +
                                    " in this assembly; there is no instance " +
                                    std::to_string(instance));
    }

    std::string name_list() const {
        std::string list;
        for (const std::string& name : names()) {
            if (!list.empty()) list += ", ";
            list += "'" + name + "'";
        }
        return list.empty() ? "no constraints" : list;
    }

    std::vector<std::unique_ptr<Unit>> units_;
    std::vector<std::unique_ptr<Global>> globals_;
};

namespace detail {

template <typename Component, typename = void>
struct InDefaults : std::true_type {};
template <typename Component>
struct InDefaults<Component, std::void_t<decltype(Component::kInDefaults)>>
    : std::bool_constant<Component::kInDefaults> {};

}  // namespace detail

// One instance of every component of a TypeList (scripts/catalog.py writes a use case's).
template <typename Assembly, typename Components>
Assembly assembly_of() {
    Assembly assembly;
    Components::for_each(
            [&](auto tag) { assembly.template emplace<typename decltype(tag)::type>(); });
    return assembly;
}

// The same without the components that say `static constexpr bool kInDefaults = false`: a solve
// scores those only when they are picked.
template <typename Assembly, typename Components>
Assembly default_assembly_of() {
    Assembly assembly;
    Components::for_each([&](auto tag) {
        using Component = typename decltype(tag)::type;
        if constexpr (detail::InDefaults<Component>::value) assembly.template emplace<Component>();
    });
    return assembly;
}

// The catalog of a domain that can build more constraints than it scores by default (others report
// `defaultConstraints().info()`):
//
//   catalog_info(defaultConstraints(), catalogConstraints())
//
// catalogConstraints() holds one instance of every buildable constraint. The result is the default
// rows, then the catalog rows whose name is not a default (default_enabled = false). A name in both
// must have the same level, weight, flippability, reward and kind, or this throws std::logic_error.
template <typename Solution>
std::vector<ConstraintInfo> catalog_info(const ConstraintAssembly<Solution>& defaults,
                                         const ConstraintAssembly<Solution>& catalog) {
    std::vector<ConstraintInfo> rows = defaults.info();
    const std::size_t default_count = rows.size();
    for (ConstraintInfo& row : catalog.info()) {
        bool known = false;
        for (std::size_t i = 0; i < default_count; ++i) {
            const ConstraintInfo& d = rows[i];
            if (d.name != row.name) continue;
            known = true;
            if (d.default_level != row.default_level || d.default_weight != row.default_weight ||
                d.level_flippable != row.level_flippable || d.reward != row.reward ||
                d.is_global != row.is_global) {
                throw std::logic_error("Constraint '" + row.name +
                                       "' is declared differently in the default and the "
                                       "catalog assembly");
            }
        }
        if (known) continue;
        row.default_enabled = false;
        rows.push_back(std::move(row));
    }
    return rows;
}

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_CONSTRAINT_ASSEMBLY_HPP
