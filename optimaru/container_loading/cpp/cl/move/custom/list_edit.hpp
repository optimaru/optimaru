#ifndef CL_MOVE_CUSTOM_LIST_EDIT_HPP
#define CL_MOVE_CUSTOM_LIST_EDIT_HPP

#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "cl/construct/construction.hpp"
#include "cl/model/domain.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

namespace cl {

// What the custom moves share. For a move, a container is in use when its list is not empty, placed
// or not; usedContainerCost counts only containers with a placed item.
//
// A move's PackingCache is reset for the problem the move is built with: build the moves anew for
// every solve, as cl/solver.cpp does.

// A random element of a list that is not empty.
template <typename T>
const T& randomOf(const std::vector<T>& list, std::mt19937_64& rng) {
    return list[static_cast<std::size_t>(
            optimaru::random_index(rng, static_cast<int>(list.size())))];
}

// The lists a move replaced, so that undo_last() can put them back.
class SavedLists {
public:
    void clear() { saved_.clear(); }
    bool empty() const { return saved_.empty(); }
    // What the first list replaced since clear() held.
    const std::vector<int>& first() const { return saved_.front().second; }

    // Replaces a container's loading order through the editor and keeps the old one.
    void replace(optimaru::OperatorContext<ContainerLoadingProblem>& ctx, int list,
                 const std::vector<int>& items) {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        std::vector<int>& current = problem.containers[static_cast<std::size_t>(list)].items;
        saved_.emplace_back(list, current);
        ctx.editor.begin_list_edit(list);
        current = items;
        ctx.editor.end_list_edit(list);
    }

    void restore(optimaru::OperatorContext<ContainerLoadingProblem>& ctx) {
        ContainerLoadingProblem& problem = ctx.editor.solution();
        for (auto saved = saved_.rbegin(); saved != saved_.rend(); ++saved) {
            ctx.editor.begin_list_edit(saved->first);
            problem.containers[static_cast<std::size_t>(saved->first)].items = saved->second;
            ctx.editor.end_list_edit(saved->first);
        }
        saved_.clear();
    }

private:
    std::vector<std::pair<int, std::vector<int>>> saved_;
};

// The fallback of a move that finds nothing to do: one random item goes to another container in
// use, where its unloading order asks. (A move that returns false is drawn again without ever being
// judged.) False when no other container is in use, or when eight draws found no item in a list.
inline bool relocateOneItem(optimaru::OperatorContext<ContainerLoadingProblem>& ctx,
                            std::mt19937_64& rng, std::vector<int>& entities, SavedLists& saved) {
    ContainerLoadingProblem& problem = ctx.editor.solution();
    const int itemCount = static_cast<int>(problem.items.size());
    if (itemCount == 0) return false;
    int item = -1;
    for (int attempt = 0; attempt < 8 && item < 0; ++attempt) {
        const int drawn = optimaru::random_index(rng, itemCount);
        if (ctx.element_list[static_cast<std::size_t>(drawn)] >= 0) item = drawn;
    }
    if (item < 0) return false;
    const int source = ctx.element_list[static_cast<std::size_t>(item)];
    std::vector<int> others;
    for (std::size_t c = 0; c < problem.containers.size(); ++c) {
        if (static_cast<int>(c) != source && !problem.containers[c].items.empty())
            others.push_back(static_cast<int>(c));
    }
    if (others.empty()) return false;
    const int target = randomOf(others, rng);
    std::vector<int> from = problem.containers[static_cast<std::size_t>(source)].items;
    from.erase(from.begin() + ctx.element_position[static_cast<std::size_t>(item)]);
    std::vector<int> to = problem.containers[static_cast<std::size_t>(target)].items;
    to.insert(to.begin() + insertPosition(problem, to, item), item);
    saved.clear();
    saved.replace(ctx, source, from);
    saved.replace(ctx, target, to);
    entities.push_back(item);
    return true;
}

}  // namespace cl

#endif  // CL_MOVE_CUSTOM_LIST_EDIT_HPP
