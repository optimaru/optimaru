#ifndef BS_MOVE_CUSTOM_CLOSE_BOX_MOVE_HPP
#define BS_MOVE_CUSTOM_CLOSE_BOX_MOVE_HPP

#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "bs/move/custom/open_set.hpp"

namespace bs {

// Takes one size out of use and sends each of its parcels to the cheapest remaining size that takes
// it. It brings a solution under maxBoxTypes, and drops a size that is not worth its fixed cost
// (boxTypeCost).
//
// The size is drawn uniformly among those in use and not required. No move when there is none, or
// when one of its parcels fits no other candidate.
class CloseBoxMove final : public OpenSetMove {
public:
    static constexpr const char* kSetting = "close_box";
    static constexpr bool kDefaultOn = true;
    static constexpr const char* kDescription =
            "take one size out of use and send its parcels "
            "to the cheapest remaining size that takes them.";

    template <typename Context>
    static std::unique_ptr<CloseBoxMove> from(const Context& context) {
        return makeFor<CloseBoxMove>(context);
    }
    using OpenSetMove::OpenSetMove;

    const char* name() const override { return "closeBox"; }

    bool apply(optimaru::OperatorContext<BoxSizingProblem>& ctx, std::mt19937_64& rng,
               std::vector<int>& entities) override {
        census(ctx.editor.solution());
        if (closable_.empty()) return false;
        const int closing =
                closable_[optimaru::random_index(rng, static_cast<int>(closable_.size()))];
        planned_[closing] = 0;
        return commit(ctx, entities, closing);
    }
};

}  // namespace bs

#endif  // BS_MOVE_CUSTOM_CLOSE_BOX_MOVE_HPP
