// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP
#define OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP

#include <cstddef>
#include <random>
#include <vector>

namespace optimaru {

// ---------------------------------------------------------------------------
// Who breaks a constraint (assignment shape)
// ---------------------------------------------------------------------------
// The places where a constraint is violated right now (a teacher with two
// lessons at once, a day over its limit), and for each an entity whose move
// could mend it. A constraint that keeps them hands them out as its
// violation_source(); DecomposedObjective::violating_entity() then draws from
// the sources of every hard constraint of the assembly, so a guided move works
// on any selection of constraints and knows none of them by name. A score
// never reads a source.
struct ViolationSource {
    virtual ~ViolationSource() = default;
    // How many places are violated now.
    virtual std::size_t violation_count() const = 0;
    // An entity behind the `index`-th of them (below violation_count()), at
    // random when several are, or -1 when none can be named.
    virtual int violating_entity(std::size_t index, std::mt19937_64& rng) const = 0;
};

// A set of dense keys 0..n-1 that is switched on and off in constant time and
// can be listed: which places are violated, kept beside the costs.
class ViolatedKeys {
public:
    void reset(std::size_t key_count) {
        items_.clear();
        position_.assign(key_count, -1);
    }
    void set(std::size_t key, bool violated) {
        int& position = position_[key];
        if ((position >= 0) == violated) return;
        if (violated) {
            position = static_cast<int>(items_.size());
            items_.push_back(static_cast<int>(key));
            return;
        }
        const int last = items_.back();
        items_[static_cast<std::size_t>(position)] = last;
        position_[static_cast<std::size_t>(last)] = position;
        items_.pop_back();
        position = -1;
    }
    bool contains(std::size_t key) const { return position_[key] >= 0; }
    std::size_t size() const { return items_.size(); }
    int operator[](std::size_t index) const { return items_[index]; }

private:
    std::vector<int> items_;
    std::vector<int> position_;  // key -> its index in items_, or -1
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP
