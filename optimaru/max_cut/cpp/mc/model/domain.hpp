#ifndef MC_DOMAIN_HPP
#define MC_DOMAIN_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "optimaru/solution/solution_traits.hpp"
#include "optimaru/score/score.hpp"

namespace mc {

// The engine's own score, without a medium level. Both levels are integers; soft is a double, exact
// for these magnitudes (< 2^53).
using Score = optimaru::Score;

// The value of a vertex without a side: during a ruin, or in a problem a C++ caller builds.
constexpr int kUnassigned = -1;
constexpr int kSideCount = 2;

// An undirected edge between two vertex indices, weight >= 0. A self-loop is never cut; parallel
// edges add up.
struct Edge {
    int source = -1;
    int target = -1;
    std::int64_t weight = 1;
};

// Two vertex indices that must be on the same side (samePartitionPairs) or on different sides
// (differentPartitionPairs). A repeated pair counts once per entry. A pair of one vertex with
// itself is never split, so as a different-side pair it always costs 1.
struct VertexPair {
    int first = -1;
    int second = -1;
};

// The problem and its solution. An unassigned vertex (side == -1) is on no side and adds nothing to
// any cost, with one exception: a same-side pair counts as split while its first vertex is assigned
// and its second is not on the same side.
struct MaxCutProblem {
    std::vector<std::string> vertexIds;  // index = entity
    std::vector<Edge> edges;
    // Per vertex: -1 = free, 0 / 1 = pinned to that side. Empty = all free (prepare() sizes it).
    std::vector<int> fixedSide;
    std::vector<VertexPair> samePartitionPairs;
    std::vector<VertexPair> differentPartitionPairs;
    // Bounds on the size of each side, inclusive; nullopt = 0 / vertexCount(). Both set and equal
    // is the exact size: the search only swaps.
    std::optional<int> minPartitionSize;
    std::optional<int> maxPartitionSize;

    // The decision variable. Per vertex: 0 / 1, -1 = unassigned. Empty = all unassigned (prepare()
    // sizes it).
    std::vector<int> side;
    // True: the search starts from `side`, and vertices at -1 take the default start. False: `side`
    // is ignored. Every solve resets it to false.
    bool warmStart = false;

    // No weights here: the defaults are the components' kDefaultWeight, and a caller changes them
    // in the constraint assembly.

    Score score;
    bool scored = false;  // set by ScoreCalculator::score and solve

    // Derived lookups, rebuilt by ScoreCalculator::prepare(), which every entry point calls.
    bool prepared = false;
    // Adjacency without self-loops: the neighbours of v are adjVertex[adjStart[v] ..
    // adjStart[v+1]), a parallel edge once per copy.
    std::vector<int> adjStart;
    std::vector<int> adjVertex;
    std::vector<std::int64_t> adjWeight;
    // The same-side partners of v, once for the pairs with v first and once for those with v
    // second. Without self-pairs.
    std::vector<int> sameAsFirstStart;
    std::vector<int> sameAsFirstPartner;
    std::vector<int> sameAsSecondStart;
    std::vector<int> sameAsSecondPartner;
    // The different-side partners of v in either position, and per vertex the number of self-pairs.
    std::vector<int> diffStart;
    std::vector<int> diffPartner;
    std::vector<int> diffSelfCount;

    int vertexCount() const { return static_cast<int>(vertexIds.size()); }
    int minSize() const { return minPartitionSize.value_or(0); }
    int max_size() const { return maxPartitionSize.value_or(vertexCount()); }
    bool exactSize() const {
        return minPartitionSize.has_value() && maxPartitionSize.has_value() &&
               *minPartitionSize == *maxPartitionSize;
    }
    bool is_pinned(int vertex) const {
        return static_cast<std::size_t>(vertex) < fixedSide.size() && fixedSide[vertex] >= 0;
    }
    int movableCount() const {
        int movable = 0;
        for (int v = 0; v < vertexCount(); ++v) movable += is_pinned(v) ? 0 : 1;
        return movable;
    }
    int sideSize(int s) const {
        int count = 0;
        for (int value : side) count += value == s ? 1 : 0;
        return count;
    }
    // Weight of the edges with both ends assigned and on different sides. Works before prepare().
    std::int64_t cutWeight() const {
        std::int64_t cut = 0;
        for (const Edge& edge : edges) {
            const int a = sideOf(edge.source);
            const int b = sideOf(edge.target);
            if (a >= 0 && b >= 0 && a != b) cut += edge.weight;
        }
        return cut;
    }
    std::int64_t totalEdgeWeight() const {
        std::int64_t total = 0;
        for (const Edge& edge : edges) total += edge.weight;
        return total;
    }
    bool isComplete() const {
        if (side.size() != vertexIds.size()) return vertexIds.empty();
        for (int value : side) {
            if (value < 0) return false;
        }
        return true;
    }

    int sideOf(int vertex) const {
        return static_cast<std::size_t>(vertex) < side.size() ? side[vertex] : kUnassigned;
    }
};

}  // namespace mc

// Entities are the vertices, the variable is MaxCutProblem::side, the values are the two sides. So
// a change move is a flip, and a swap exchanges two vertices of different sides. A vertex with a
// fixedSide is pinned: never moved, swapped or ruined.
template <>
struct optimaru::SolutionTraits<mc::MaxCutProblem> {
    static constexpr optimaru::Shape shape = optimaru::Shape::Assignment;
    static int entity_count(const mc::MaxCutProblem& problem) { return problem.vertexCount(); }
    static int value_count(const mc::MaxCutProblem& /*problem*/) { return mc::kSideCount; }
    static int value_of(const mc::MaxCutProblem& problem, int vertex) {
        return problem.side[vertex];
    }
    static void assign(mc::MaxCutProblem& problem, int vertex, int value) {
        problem.side[vertex] = value;
    }
    static bool is_pinned(const mc::MaxCutProblem& problem, int vertex) {
        return problem.is_pinned(vertex);
    }
};

#endif  // MC_DOMAIN_HPP
