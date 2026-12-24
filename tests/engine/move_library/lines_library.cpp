// A move library for toy::Lines, the sequence shape: a move that writes through the editor's list
// calls and undoes itself, and one that only says what two lists hold afterwards.
#include <algorithm>
#include <cstddef>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "model.hpp"

namespace {

using toy::Lines;

// Reverses a random segment of a random list.
class Flip final : public optimaru::MoveOperator<Lines> {
public:
    const char* name() const override { return "flip"; }
    bool apply(optimaru::OperatorContext<Lines>& ctx, std::mt19937_64& rng,
               std::vector<int>& elements) override {
        const Lines& now = ctx.editor.solution();
        list_ = optimaru::random_index(rng, static_cast<int>(now.lists.size()));
        const std::vector<int>& list = now.lists[static_cast<std::size_t>(list_)];
        const int size = static_cast<int>(list.size());
        if (size < 2) return false;
        first_ = optimaru::random_index(rng, size - 1);
        last_ = first_ + 1 + optimaru::random_index(rng, size - 1 - first_);
        // The engine's element index knows the list as it is.
        const int moved = list[static_cast<std::size_t>(first_)];
        if (ctx.element_list[static_cast<std::size_t>(moved)] != list_ ||
            ctx.element_position[static_cast<std::size_t>(moved)] != first_) {
            throw std::logic_error("the element index is out of date");
        }
        elements.assign(list.begin() + first_, list.begin() + last_ + 1);
        ctx.editor.reverse(list_, first_, last_);
        return true;
    }
    void undo_last(optimaru::OperatorContext<Lines>& ctx) override {
        ctx.editor.reverse(list_, first_, last_);
    }

private:
    int list_ = 0;
    int first_ = 0;
    int last_ = 0;
};

// Two lists exchange their ends.
class Tails final : public optimaru::ListBatchMove<Lines> {
public:
    const char* name() const override { return "tails"; }
    bool propose(const Lines& now, std::mt19937_64& rng,
                 std::vector<optimaru::ListChange>& changes) override {
        for (int list : {0, 1}) {
            const std::vector<int>& held = now.lists[static_cast<std::size_t>(list)];
            changes.push_back({list, held});
            cut_[list] = optimaru::random_index(rng, static_cast<int>(held.size()) + 1);
        }
        std::vector<int>& a = changes[0].elements;
        std::vector<int>& b = changes[1].elements;
        const std::vector<int> end_of_a(a.begin() + cut_[0], a.end());
        a.erase(a.begin() + cut_[0], a.end());
        a.insert(a.end(), b.begin() + cut_[1], b.end());
        b.erase(b.begin() + cut_[1], b.end());
        b.insert(b.end(), end_of_a.begin(), end_of_a.end());
        return true;
    }

private:
    int cut_[2] = {0, 0};
};

}  // namespace

OPTIMARU_MOVE_LIBRARY(toy::Lines, moves, lines) {
    if (lines.lists.size() < 2) return;
    moves.add_move_operator(std::make_unique<Flip>());
    moves.add_move_operator(std::make_unique<Tails>());
}
