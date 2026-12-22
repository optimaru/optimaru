// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP
#define OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "optimaru/utils/bits.hpp"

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

// A set of dense keys 0..n-1, one bit each, switched on and off in constant
// time and listed in ascending order: which places are violated, kept beside
// the costs. What it answers depends on the keys in it and not on the order
// they came in, so a search that writes a rejected move and undoes it draws
// what one that only previews it draws.
class ViolatedKeys {
public:
    void reset(std::size_t key_count) {
        size_ = 0;
        words_.assign((key_count + 63) / 64, 0);
        block_counts_.assign((words_.size() + kBlockWords - 1) / kBlockWords, 0);
    }
    void set(std::size_t key, bool violated) {
        std::uint64_t& word = words_[key / 64];
        const std::uint64_t bit = std::uint64_t{1} << (key % 64);
        if (((word & bit) != 0) == violated) return;
        word ^= bit;
        const int change = violated ? 1 : -1;
        size_ += change;
        block_counts_[key / 64 / kBlockWords] += change;
    }
    bool contains(std::size_t key) const { return (words_[key / 64] >> (key % 64) & 1) != 0; }
    std::size_t size() const { return static_cast<std::size_t>(size_); }
    // The `index`-th smallest key of the set (below size()).
    int operator[](std::size_t index) const {
        int left = static_cast<int>(index);
        std::size_t block = 0;
        while (left >= block_counts_[block]) left -= block_counts_[block++];
        std::size_t at = block * kBlockWords;
        for (int count = bit_count(words_[at]); left >= count; count = bit_count(words_[at])) {
            left -= count;
            ++at;
        }
        std::uint64_t word = words_[at];
        for (; left > 0; --left) word &= word - 1;
        return static_cast<int>(at * 64) + lowest_bit(word);
    }

private:
    static constexpr std::size_t kBlockWords = 8;
    int size_ = 0;
    std::vector<std::uint64_t> words_;
    std::vector<int> block_counts_;  // keys in each run of kBlockWords words
};

}  // namespace optimaru

#endif  // OPTIMARU_SCORE_CONSTRAINT_VIOLATION_SOURCE_HPP
