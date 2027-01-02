#ifndef BS_MOVE_CUSTOM_OPEN_BOX_MOVE_HPP
#define BS_MOVE_CUSTOM_OPEN_BOX_MOVE_HPP

#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "bs/move/custom/open_set.hpp"

namespace bs {

// Puts one more size into use and pulls in every parcel it serves cheaper than its current size.
//
// The size is drawn uniformly among those not in use. No move when all are in use, when the limit
// is reached, or when no parcel would move.
class OpenBoxMove final : public OpenSetMove {
public:
    static constexpr const char* kSetting = "open_box";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "put one more size into use and pull in every "
            "parcel it serves cheaper. No move at max_box_types.";

    template <typename Context>
    static std::unique_ptr<OpenBoxMove> from(const Context& context) {
        return makeFor<OpenBoxMove>(context);
    }
    using OpenSetMove::OpenSetMove;

    const char* name() const override { return "openBox"; }

    bool apply(optimaru::OperatorContext<BoxSizingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        const BoxSizingProblem& problem = ctx.editor.solution();
        census(problem);
        if (closed_.empty() || atLimit(problem)) return false;
        planned_[closed_[optimaru::random_index(rng, static_cast<int>(closed_.size()))]] = 1;
        return commit(ctx, entities, -1);
    }
};

}  // namespace bs

#endif  // BS_MOVE_CUSTOM_OPEN_BOX_MOVE_HPP
