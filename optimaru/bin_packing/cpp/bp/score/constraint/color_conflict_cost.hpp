#ifndef BP_SCORE_CONSTRAINT_COLOR_CONFLICT_COST_HPP
#define BP_SCORE_CONSTRAINT_COLOR_CONFLICT_COST_HPP

#include "bp/score/constraint/common.hpp"

namespace bp {

// Items sharing a bin with another item of their colour. Per bin: the sum over the colours of
// max(0, n_c - 1). The exponent shapes the bin's sum: red x3 + blue x2 at exponent 2 is 3^2 = 9. An
// item adds 1 when another member has its colour, so the delta is O(members), O(1) for a colour no
// other item has.
struct ColorConflictCost final : BpUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ColorConflictCost(double weight = kDefaultWeight)
        : BpUnitConstraint("colorConflictCost", weight, kDefaultLevel) {}
    void on_reset(const BinPackingProblem& problem) override {
        detail::requirePrepared(problem);
        seen_.assign(static_cast<std::size_t>(problem.colorClassCount), 0);
    }
    double cost(const BinPackingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        // Coloured members - distinct colours.
        int excess = 0;
        for (int item : members) {
            const int cls = problem.colorClass[item];
            if (cls < 0) continue;
            if (seen_[cls])
                ++excess;
            else
                seen_[cls] = 1;
        }
        for (int item : members) {
            const int cls = problem.colorClass[item];
            if (cls >= 0) seen_[cls] = 0;
        }
        return static_cast<double>(excess);
    }
    bool supports_delta() const override { return true; }
    double delta_cost(const BinPackingProblem& problem, int /*unit*/,
                      const std::vector<int>& members, int entity) const override {
        const int cls = problem.colorClass[entity];
        if (cls < 0) return 0.0;
        for (int item : members) {
            if (item != entity && problem.colorClass[item] == cls) return 1.0;
        }
        return 0.0;
    }

private:
    // Scratch for cost(): one flag per colour, all 0 between calls.
    mutable std::vector<char> seen_;
};

}  // namespace bp

#endif  // BP_SCORE_CONSTRAINT_COLOR_CONFLICT_COST_HPP
