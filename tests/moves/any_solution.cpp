// A move library for any solution type: tests/test_moves.py compiles it once for each, with the
// model's header and type as macros,
//
//     -DMODEL_HEADER="ks/model/domain.hpp" -DMODEL_SOLUTION=ks::KnapsackProblem
//
// and checks with its counters that its moves took part in the solve. They are the plainest of the
// type's shape, written against SolutionTraits as the engine's own small moves are.
#include <atomic>
#include <cstddef>
#include <memory>
#include <random>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include MODEL_HEADER

namespace {

std::atomic<long> engines{0};  // the starts of a solve add their moves at the same time
std::atomic<long> drawn{0};
std::atomic<long> kept{0};

template <typename Solution, optimaru::Shape = optimaru::SolutionTraits<Solution>::shape>
class AnyMove;

// Two entities exchange their values: a move that every use case can take, also one whose values
// each belong to one entity (quadratic assignment).
template <typename Solution>
class AnyMove<Solution, optimaru::Shape::Assignment> final : public optimaru::BatchMove<Solution> {
    using Traits = optimaru::SolutionTraits<Solution>;

public:
    const char* name() const override { return "any_exchange"; }

    bool propose(const Solution& solution, std::mt19937_64& rng,
                 std::vector<optimaru::EntityChange>& changes) override {
        ++drawn;
        const int a = optimaru::random_index(rng, Traits::entity_count(solution));
        const int b = optimaru::random_index(rng, Traits::entity_count(solution));
        for (int entity : {a, b}) {
            if (optimaru::entity_is_pinned<Traits>(solution, entity)) return false;
            if (Traits::value_of(solution, entity) < 0) return false;
        }
        if (Traits::value_of(solution, a) == Traits::value_of(solution, b)) return false;
        changes = {{a, Traits::value_of(solution, b)}, {b, Traits::value_of(solution, a)}};
        return true;
    }

    void outcome(optimaru::MoveOutcome outcome) override {
        if (outcome != optimaru::MoveOutcome::Rejected) ++kept;
    }
};

// Takes one element out of its list and puts it into any place of any list.
template <typename Solution>
class AnyMove<Solution, optimaru::Shape::Sequence> final : public optimaru::MoveOperator<Solution> {
    using Traits = optimaru::SolutionTraits<Solution>;

public:
    const char* name() const override { return "any_relocate"; }

    bool apply(optimaru::OperatorContext<Solution>& ctx, std::mt19937_64& rng,
               std::vector<int>& elements) override {
        ++drawn;
        const Solution& solution = ctx.editor.solution();
        const int element = optimaru::random_index(rng, Traits::element_count(solution));
        from_ = ctx.element_list[static_cast<std::size_t>(element)];
        if (from_ < 0) return false;  // in no list
        from_place_ = ctx.element_position[static_cast<std::size_t>(element)];
        to_ = optimaru::random_index(rng, Traits::list_count(solution));
        const int places = Traits::list_size(solution, to_) + (to_ == from_ ? 0 : 1);
        to_place_ = optimaru::random_index(rng, places);
        relocate(ctx.editor, from_, from_place_, to_, to_place_);
        elements.push_back(element);
        return true;
    }

    void undo_last(optimaru::OperatorContext<Solution>& ctx) override {
        relocate(ctx.editor, to_, to_place_, from_, from_place_);
    }

    void outcome(optimaru::MoveOutcome outcome) override {
        if (outcome != optimaru::MoveOutcome::Rejected) ++kept;
    }

private:
    static void relocate(optimaru::Editor<Solution>& editor, int from, int from_place, int to,
                         int to_place) {
        const int element = editor.remove(from, from_place);
        editor.insert(to, to_place, element);
    }

    int from_ = 0;
    int from_place_ = 0;
    int to_ = 0;
    int to_place_ = 0;
};

// Two lists exchange their ends: a move that only says what each holds afterwards.
template <typename Solution>
class AnyEnds final : public optimaru::ListBatchMove<Solution> {
    using Traits = optimaru::SolutionTraits<Solution>;

public:
    const char* name() const override { return "any_ends"; }

    bool propose(const Solution& solution, std::mt19937_64& rng,
                 std::vector<optimaru::ListChange>& changes) override {
        ++drawn;
        const int a = optimaru::random_index(rng, Traits::list_count(solution));
        const int b = optimaru::random_index(rng, Traits::list_count(solution));
        if (a == b) return false;
        const int cut_a = optimaru::random_index(rng, Traits::list_size(solution, a) + 1);
        const int cut_b = optimaru::random_index(rng, Traits::list_size(solution, b) + 1);
        changes = {{a, joined(solution, a, cut_a, b, cut_b)},
                   {b, joined(solution, b, cut_b, a, cut_a)}};
        return true;
    }

    void outcome(optimaru::MoveOutcome outcome) override {
        if (outcome != optimaru::MoveOutcome::Rejected) ++kept;
    }

private:
    // The start of one list, up to its cut, and the end of the other, from its cut.
    static std::vector<int> joined(const Solution& solution, int start, int start_cut, int end,
                                   int end_cut) {
        std::vector<int> elements;
        for (int p = 0; p < start_cut; ++p) {
            elements.push_back(Traits::element_at(solution, start, p));
        }
        for (int p = end_cut; p < Traits::list_size(solution, end); ++p) {
            elements.push_back(Traits::element_at(solution, end, p));
        }
        return elements;
    }
};

template <typename Solution>
void add_moves(optimaru::LibraryMoves<Solution>& moves) {
    moves.add_move_operator(std::make_unique<AnyMove<Solution>>());
    if constexpr (optimaru::SolutionTraits<Solution>::shape == optimaru::Shape::Sequence) {
        moves.add_move_operator(std::make_unique<AnyEnds<Solution>>());
    }
}

}  // namespace

extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT long engine_count() { return engines; }
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT long drawn_count() { return drawn; }
extern "C" OPTIMARU_MOVE_LIBRARY_EXPORT long kept_count() { return kept; }

OPTIMARU_MOVE_LIBRARY(MODEL_SOLUTION, moves, solution) {
    ++engines;
    add_moves(moves);
}
