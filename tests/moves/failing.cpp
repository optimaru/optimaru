// A move library that fails in the way FAILURE says (tests/test_moves.py), for the solution type
// MODEL_SOLUTION of MODEL_HEADER.
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include MODEL_HEADER

namespace {

class Failing final : public optimaru::BatchMove<MODEL_SOLUTION> {
public:
    const char* name() const override { return "failing"; }

    bool propose(const MODEL_SOLUTION&, std::mt19937_64&,
                 std::vector<optimaru::EntityChange>& changes) override {
        if (FAILURE == 5) changes = {{0, 0}, {0, 1}};
        if (FAILURE == 6) changes = {{-1, 0}};
        if (FAILURE == 7) throw std::runtime_error("a move gave up");
        return true;
    }
};

}  // namespace

OPTIMARU_MOVE_LIBRARY(MODEL_SOLUTION, moves, solution) {
    if (FAILURE == 1) throw std::invalid_argument("no such setting");
    if (FAILURE == 2) throw std::runtime_error("out of luck");
    if (FAILURE == 3) moves.add_move_operator(nullptr);
    if (FAILURE == 4) moves.add_move_operator(std::make_unique<Failing>(), -1.0);
    if (FAILURE >= 5) moves.add_move_operator(std::make_unique<Failing>());
}
