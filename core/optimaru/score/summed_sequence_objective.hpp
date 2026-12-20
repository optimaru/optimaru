// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SCORE_SUMMED_SEQUENCE_OBJECTIVE_HPP
#define OPTIMARU_SCORE_SUMMED_SEQUENCE_OBJECTIVE_HPP

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/levels.hpp"
#include "optimaru/score/objective.hpp"

#if defined(__GNUC__) || defined(__clang__)
#define OPTIMARU_SUMMED_INLINE __attribute__((always_inline))
#else
#define OPTIMARU_SUMMED_INLINE
#endif

namespace optimaru {

// ---------------------------------------------------------------------------
// SummedSequenceObjective
// ---------------------------------------------------------------------------
// A sequence-shape objective assembled at compile time from terms. Each term
// is the summary of a list plus the costs read off that summary. A move's
// candidate list is a handful of runs of the current lists, and the summary
// of a run comes from tables kept per list. A preview is therefore one loop
// over the runs with every term's arithmetic inlined into it: no virtual
// call and no pass per term. Every preview kind is served. A term costs what
// its own list holds, so the score is a sum over lists: a list's weighted
// costs are cached and swapped on each edit.
//
// One objective serves one search thread: the previews are const but build
// the segment tables on first use, so two threads must not preview through
// the same objective at once (each parallel start makes its own).
//
// It is the counterpart of DecomposedObjective for a fixed set of costs that
// a use case scores on every step (vehicle routing's core constraints): the
// set is a template argument, so there is nothing to choose at run time,
// and a cost the summaries cannot express belongs in a DecomposedObjective.
//
// There are two kinds of term.
//
//   A sum term: the summary is a value per element plus a value per leg,
//   added up. A leg is the junction between two consecutive elements, or
//   between the list's start or end and its first or last element. The sum
//   over a run [b, e) is a difference of prefix sums.
//     using Sum;                       a value type: Sum{} is zero, + and - work
//     static constexpr bool kElements; whether element() adds anything
//     static constexpr bool kLegs;     whether leg() adds anything
//     Sum element(const Solution&, int element) const;   (only when kElements)
//     Sum leg(const Solution&, const Junction&) const;   (only when kLegs)
//     std::int64_t cost(const Solution&, int list, const Sum&) const;  raw, >= 0
//     Level level; std::int64_t weight;
//
//   A segment term: the summary joins runs in order but has no inverse (the
//   time-window segments of a route). The summary of a run comes from one of:
//     - a prefix or suffix array of the list, for a run at either end of it
//       (most runs are);
//     - one join of two entries of a disjoint sparse table, per list and
//       direction, for any other run.
//   Each is built on the first query after a change.
//   A cost the summary only bounds is counted exactly by a walk of a state
//   (an arrival time) along the candidate list. The walk skips a piece whose
//   summary says it charges nothing there. It also stops within a piece once
//   its state equals the one the piece's own list has at that position now:
//   the rest of the piece then charges what it charges now, a difference of
//   that list's running charge.
//     using Seg;    the summary of a run, kept in the tables
//     using Acc;    a list being put together: what its costs read
//     using State;  the walk's state at an element (has ==)
//     using Leg;    what the summaries read of a leg
//     Leg leg(const Solution&, const Junction&) const;
//     Seg element(const Solution&, int element) const;
//     Seg join(const Solution&, const Seg&, const Leg&, const Seg&) const;
//     Acc start(const Solution&, const Route&) const;    before the first element
//     State enter(const Solution&, const Acc&, const Leg&) const;  at the next run's first
//     bool free(const Solution&, const Seg& run, const State& entry) const;
//         true: the run, entered in `entry`, charges nothing
//     Acc pass(const Solution&, const Acc&, const State& entry, const Seg& run, bool free) const;
//     Acc close(const Solution&, const Acc&, const Leg& end) const;  a list with elements
//     State next(const Solution&, const State&, int from, const Leg&, int to) const;
//     std::int64_t charge(const Solution&, const State&, int element) const;
//     template <class Exact, class Emit>
//     void costs(const Solution&, int list, const Acc& whole, Exact&& exact, Emit&& emit) const;
//         exact(): the summed charge of the list (the walk, run on demand);
//         emit(level, weighted cost) once per cost
//     bool active(const Solution&) const;
//         optional. false: the term costs nothing on this solution whatever
//         its lists hold, so it is skipped until the next rebuild()
//
// The domain:
//   using Solution; using Route; using Junction;
//   static int list_count(const Solution&);
//   static const std::vector<int>& elements(const Solution&, int list);
//   static Route route(const Solution&, int list);
//       what every leg of the list reads (its depots, its matrix)
//   static Junction junction(const Solution&, const Route&, int from, int to);
//       the leg the list drives from element `from` to element `to`;
//       from = -1: the list's start, to = -1: its end
//   static bool legs_fit(const Solution&, const Route&, int source);
//       the legs kept for list `source` are the ones `route` drives; when
//       not, a piece of `source` is read leg by leg
//   static Score score(std::int64_t hard, std::int64_t medium, std::int64_t soft);
//       from the three levels' summed penalties
//   static constexpr bool kAlikeListsScoreAlike;   see Objective

namespace summed_detail {
template <typename T, typename = void>
struct IsSegment : std::false_type {};
template <typename T>
struct IsSegment<T, std::void_t<typename T::Seg>> : std::true_type {};
template <typename T, bool = IsSegment<T>::value>
struct SummaryOf {
    using type = typename T::Sum;
};
template <typename T>
struct SummaryOf<T, true> {
    using type = typename T::Acc;
};
template <typename T, typename S, typename = void>
struct HasActive : std::false_type {};
template <typename T, typename S>
struct HasActive<T, S,
                 std::void_t<decltype(std::declval<const T&>().active(std::declval<const S&>()))>>
    : std::true_type {};
// What a prefix row keeps of a term: 0 nothing (a segment term), 1 its
// element sum, 2 its leg sums, 3 both.
template <typename T, bool = IsSegment<T>::value>
struct PrefixKind : std::integral_constant<int, (T::kElements ? 1 : 0) + (T::kLegs ? 2 : 0)> {};
template <typename T>
struct PrefixKind<T, true> : std::integral_constant<int, 0> {};
}  // namespace summed_detail

template <typename Domain, typename... Terms>
class SummedSequenceObjective final : public Objective<typename Domain::Solution> {
    static_assert(sizeof...(Terms) > 0, "SummedSequenceObjective needs at least one term");

public:
    using Solution = typename Domain::Solution;
    using Route = typename Domain::Route;
    using Junction = typename Domain::Junction;
    using Sums = std::tuple<typename summed_detail::SummaryOf<Terms>::type...>;

    SummedSequenceObjective() = default;
    explicit SummedSequenceObjective(Terms... terms) : terms_(std::move(terms)...) {}

    // The summed penalties of each level, weighted, as score() reads them.
    struct Levels {
        std::int64_t hard = 0, medium = 0, soft = 0;
        Levels& operator+=(const Levels& o) {
            hard += o.hard;
            medium += o.medium;
            soft += o.soft;
            return *this;
        }
        Levels& operator-=(const Levels& o) {
            hard -= o.hard;
            medium -= o.medium;
            soft -= o.soft;
            return *this;
        }
        void add(Level level, std::int64_t value) {
            switch (level) {
                case Level::Hard:
                    hard += value;
                    break;
                case Level::Medium:
                    medium += value;
                    break;
                case Level::Soft:
                    soft += value;
                    break;
            }
        }
    };

    // The terms, to set a weight or a level. Call rebuild() after a change:
    // the cached costs of the lists keep the old values until then.
    std::tuple<Terms...>& terms() { return terms_; }
    const Levels& penalties() const { return total_; }

    void rebuild(Solution& solution) override {
        solution_ = &solution;
        for_each_term([&](auto i, const auto& term) {
            if constexpr (summed_detail::HasActive<term_t<i>, Solution>::value) {
                active_[i] = term.active(solution);
            } else {
                active_[i] = true;
            }
        });
        const int lists = Domain::list_count(solution);
        tables_.resize(static_cast<std::size_t>(lists));
        segments_.resize(static_cast<std::size_t>(lists));
        whole_.assign(static_cast<std::size_t>(lists), Sums{});
        cached_.assign(static_cast<std::size_t>(lists), Levels{});
        total_ = Levels{};
        for (int list = 0; list < lists; ++list) after_list_edit(list);
    }

    void before_list_edit(int list) override { total_ -= cached_[index(list)]; }

    void after_list_edit(int list) override {
        rebuild_table(list);
        const std::vector<int>& elements = Domain::elements(*solution_, list);
        const Row& last = tables_[index(list)].back();
        const Route route = Domain::route(*solution_, list);
        Sums whole;
        const Junction into =
                Domain::junction(*solution_, route, -1, elements.empty() ? -1 : elements.front());
        const Junction out =
                Domain::junction(*solution_, route, elements.empty() ? -1 : elements.back(), -1);
        for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
            using T = term_t<i>;
            auto& sum = std::get<i>(whole);
            if constexpr (summed_detail::IsSegment<T>::value) {
                sum = std::get<i>(segments_[index(list)]).whole;
            } else if (!elements.empty()) {
                const auto& prefix = std::get<i>(last);
                if constexpr (T::kElements) sum = sum + prefix.element;
                if constexpr (T::kLegs) {
                    sum = sum + prefix.forward + term.leg(*solution_, into) +
                          term.leg(*solution_, out);
                }
            }
        });
        whole_[index(list)] = whole;
        cached_[index(list)] = levels_of(list, whole, [&](auto i) {
            return std::get<decltype(i)::value>(segments_[index(list)]).cum.back();
        });
        total_ += cached_[index(list)];
    }

    Score score() override { return Domain::score(total_.hard, total_.medium, total_.soft); }

    bool has_previews() const override { return solution_ != nullptr; }
    bool alike_lists_score_alike() const override { return Domain::kAlikeListsScoreAlike; }

    bool preview_segment_move(int from_list, int start, int len, int to_list, int insert_at,
                              Score& out) override {
        if (len <= 0) return false;
        const int from_size = size(from_list);
        const Piece segment{from_list, start, start + len, false};
        Run runs[2];
        runs[0].list = from_list;
        runs[0].add({from_list, 0, start, false});
        runs[0].add({from_list, start + len, from_size, false});
        if (from_list == to_list) {
            runs[0].insert_at(insert_at, segment);
            out = preview(runs, 1);
            return true;
        }
        runs[1].list = to_list;
        runs[1].add({to_list, 0, insert_at, false});
        runs[1].add(segment);
        runs[1].add({to_list, insert_at, size(to_list), false});
        out = preview(runs, 2);
        return true;
    }
    bool preview_swap(int l1, int p1, int l2, int p2, Score& out) override {
        Run runs[2];
        if (l1 == l2) {
            if (p1 == p2) {
                out = score();
                return true;
            }
            const int a = p1 < p2 ? p1 : p2, b = p1 < p2 ? p2 : p1;
            runs[0].list = l1;
            runs[0].add({l1, 0, a, false});
            runs[0].add({l1, b, b + 1, false});
            runs[0].add({l1, a + 1, b, false});
            runs[0].add({l1, a, a + 1, false});
            runs[0].add({l1, b + 1, size(l1), false});
            out = preview(runs, 1);
            return true;
        }
        runs[0].list = l1;
        runs[0].add({l1, 0, p1, false});
        runs[0].add({l2, p2, p2 + 1, false});
        runs[0].add({l1, p1 + 1, size(l1), false});
        runs[1].list = l2;
        runs[1].add({l2, 0, p2, false});
        runs[1].add({l1, p1, p1 + 1, false});
        runs[1].add({l2, p2 + 1, size(l2), false});
        out = preview(runs, 2);
        return true;
    }
    bool preview_reverse(int list, int first, int last, Score& out) override {
        Run run;
        run.list = list;
        run.add({list, 0, first, false});
        run.add({list, first, last + 1, true});
        run.add({list, last + 1, size(list), false});
        out = preview(&run, 1);
        return true;
    }
    bool preview_tail_swap(int l1, int c1, int l2, int c2, Score& out) override {
        if (l1 == l2) return false;
        Run runs[2];
        runs[0].list = l1;
        runs[0].add({l1, 0, c1, false});
        runs[0].add({l2, c2, size(l2), false});
        runs[1].list = l2;
        runs[1].add({l2, 0, c2, false});
        runs[1].add({l1, c1, size(l1), false});
        out = preview(runs, 2);
        return true;
    }
    bool preview_exchange(int l1, int p1, int len1, int l2, int p2, int len2, Score& out) override {
        if (l1 == l2) return false;
        Run runs[2];
        runs[0].list = l1;
        runs[0].add({l1, 0, p1, false});
        runs[0].add({l2, p2, p2 + len2, false});
        runs[0].add({l1, p1 + len1, size(l1), false});
        runs[1].list = l2;
        runs[1].add({l2, 0, p2, false});
        runs[1].add({l1, p1, p1 + len1, false});
        runs[1].add({l2, p2 + len2, size(l2), false});
        out = preview(runs, 2);
        return true;
    }
    // The hottest preview (every repair slot). Sum terms take a direct delta
    // on the list's whole sum: the leg prev -> next gives way to prev ->
    // element -> next. An active segment term reads the run of three pieces.
    bool preview_insert(int list, int pos, int element, Score& out) override {
        const std::vector<int>& elements = Domain::elements(*solution_, list);
        const int n = static_cast<int>(elements.size());
        const int prev = pos == 0 ? -1 : elements[static_cast<std::size_t>(pos - 1)];
        const int next = pos == n ? -1 : elements[static_cast<std::size_t>(pos)];
        const Route route = Domain::route(*solution_, list);
        const Junction gone = Domain::junction(*solution_, route, prev, next);
        const Junction into = Domain::junction(*solution_, route, prev, element);
        const Junction out_of = Domain::junction(*solution_, route, element, next);
        Sums sums = whole_[index(list)];
        for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
            using T = term_t<i>;
            if constexpr (!summed_detail::IsSegment<T>::value) {
                auto& sum = std::get<i>(sums);
                if constexpr (T::kElements) sum = sum + term.element(*solution_, element);
                if constexpr (T::kLegs) {
                    if (n > 0) sum = sum - term.leg(*solution_, gone);
                    sum = sum + term.leg(*solution_, into) + term.leg(*solution_, out_of);
                }
            }
        });
        Run run;
        Notes notes;
        if (any_segment_active()) {
            run.list = list;
            run.add({list, 0, pos, false});
            run.add({-1, element, element + 1, false});
            run.add({list, pos, n, false});
            const Sums timed = sums_of<kSegmentsOnly>(run, route, notes);
            for_each_term([&](auto i, const auto&) OPTIMARU_SUMMED_INLINE {
                if constexpr (summed_detail::IsSegment<term_t<i>>::value) {
                    std::get<i>(sums) = std::get<i>(timed);
                }
            });
        }
        Levels total = total_;
        total -= cached_[index(list)];
        total += levels_of(list, sums, [&](auto i) {
            return exact_charge<decltype(i)::value>(run, route, notes);
        });
        out = Domain::score(total.hard, total.medium, total.soft);
        return true;
    }

private:
    template <std::size_t I>
    using term_t = std::tuple_element_t<I, std::tuple<Terms...>>;
    bool any_segment_active() const {
        bool any = false;
        for_each_term([&](auto i, const auto&) {
            if constexpr (summed_detail::IsSegment<term_t<i>>::value) any = any || active_[i];
        });
        return any;
    }

    // Prefix k of one sum term: its sum over the first k elements of a list.
    // `forward` holds the internal legs (the leg into element k-1 from element
    // k-2), `reverse` the same legs driven the other way, so a run [b, e) has
    // the legs forward[e] - forward[b + 1]. Only what the term adds is kept;
    // nothing for a segment term.
    template <typename Term, int Kind = summed_detail::PrefixKind<Term>::value>
    struct Prefix {};
    template <typename Term>
    struct Prefix<Term, 1> {
        typename Term::Sum element{};
    };
    template <typename Term>
    struct Prefix<Term, 2> {
        typename Term::Sum forward{}, reverse{};
    };
    template <typename Term>
    struct Prefix<Term, 3> {
        typename Term::Sum element{}, forward{}, reverse{};
    };
    using Row = std::tuple<Prefix<Terms>...>;

    // A disjoint sparse table of a segment term over one list in one
    // direction: level h splits the positions into blocks of 2^h and keeps,
    // for every position of a block, the segment from it to the block's
    // middle (left half) or from the middle to it (right half); a run of two
    // positions or more is one join of two entries.
    template <typename Term>
    struct SparseTable {
        using Seg = typename Term::Seg;
        std::vector<typename Term::Leg> legs;  // legs[k]: position k - 1 -> position k
        std::vector<std::vector<Seg>> levels;
        std::vector<Seg> leaves;
        bool valid = false;

        void build(const Solution& solution, const Term& term, const Route& route,
                   const std::vector<int>& elements, bool backward) {
            const std::size_t n = elements.size();
            auto at = [&](std::size_t k) { return elements[backward ? n - 1 - k : k]; };
            leaves.resize(n);
            legs.resize(n);
            for (std::size_t k = 0; k < n; ++k) {
                leaves[k] = term.element(solution, at(k));
                if (k > 0)
                    legs[k] =
                            term.leg(solution, Domain::junction(solution, route, at(k - 1), at(k)));
            }
            std::size_t depth = 1;
            while ((std::size_t{1} << depth) < n) ++depth;
            levels.resize(depth + 1);
            for (std::size_t h = 1; h <= depth; ++h) {
                std::vector<Seg>& level = levels[h];
                level.resize(n);
                const std::size_t half = std::size_t{1} << (h - 1);
                for (std::size_t mid = half; mid < n; mid += 2 * half) {
                    Seg run = leaves[mid - 1];
                    level[mid - 1] = run;
                    for (std::size_t i = mid - 1; i-- > mid - half;) {
                        run = term.join(solution, leaves[i], legs[i + 1], run);
                        level[i] = run;
                    }
                    run = leaves[mid];
                    level[mid] = run;
                    const std::size_t stop = mid + half < n ? mid + half : n;
                    for (std::size_t j = mid + 1; j < stop; ++j) {
                        run = term.join(solution, run, legs[j], leaves[j]);
                        level[j] = run;
                    }
                }
            }
            valid = true;
        }

        Seg of(const Solution& solution, const Term& term, std::size_t begin,
               std::size_t end) const {
            const std::size_t last = end - 1;
            if (begin == last) return leaves[begin];
            std::size_t h = 1;
            while (((begin ^ last) >> h) != 0) ++h;
            const std::size_t mid = (last >> (h - 1)) << (h - 1);
            return term.join(solution, levels[h][begin], legs[mid], levels[h][last]);
        }
    };

    // Per list, of a segment term: the tables (lazy), and the list as it is:
    // its state at each position, the charge before it (cum[k] over the first
    // k), and its whole summary.
    template <typename Term, bool Segment = summed_detail::IsSegment<Term>::value>
    struct SegmentData {};
    template <typename Term>
    struct SegmentData<Term, true> {
        mutable SparseTable<Term> forward, backward;
        // prefix[k]: the segment of [0, k); suffix[k]: of [k, n). Most runs start
        // a list or end it, so these answer them without the table.
        mutable std::vector<typename Term::Seg> prefix, suffix;
        mutable bool ends_valid = false;
        std::vector<typename Term::State> state;
        std::vector<std::int64_t> cum;
        typename Term::Acc whole{};
    };
    using Segments = std::tuple<SegmentData<Terms>...>;

    struct Piece {
        int list;  // -1: one detached element, `begin`
        int begin;
        int end;
        bool reversed;
    };
    struct Run {
        static constexpr int kCapacity = 7;
        int list = -1;
        int count = 0;
        Piece pieces[kCapacity];
        void add(const Piece& piece) {
            assert(count < kCapacity);
            pieces[count++] = piece;
        }
        void insert_at(int index, const Piece& piece) {
            if (piece.end <= piece.begin) return;
            assert(count + 2 <= kCapacity);  // a split adds two pieces
            int at = 0, offset = 0;
            while (at < count && offset + (pieces[at].end - pieces[at].begin) <= index) {
                offset += pieces[at].end - pieces[at].begin;
                ++at;
            }
            if (at < count && offset < index) {
                const Piece whole = pieces[at];
                Piece first = whole, second = whole;
                first.end = whole.begin + (index - offset);
                second.begin = first.end;
                for (int i = count; i > at + 1; --i) pieces[i] = pieces[i - 1];
                pieces[at] = first;
                pieces[at + 1] = second;
                ++count;
                ++at;
            }
            for (int i = count; i > at; --i) pieces[i] = pieces[i - 1];
            pieces[at] = piece;
            ++count;
        }
    };

    template <typename F>
    OPTIMARU_SUMMED_INLINE void for_each_term(F&& f) const {
        for_each_term(std::forward<F>(f), std::index_sequence_for<Terms...>{});
    }
    template <typename F, std::size_t... I>
    OPTIMARU_SUMMED_INLINE void for_each_term(F&& f, std::index_sequence<I...>) const {
        (f(std::integral_constant<std::size_t, I>{}, std::get<I>(terms_)), ...);
    }

    static std::size_t index(int list) { return static_cast<std::size_t>(list); }
    int size(int list) const { return static_cast<int>(Domain::elements(*solution_, list).size()); }

    void rebuild_table(int list) {
        const std::vector<int>& elements = Domain::elements(*solution_, list);
        std::vector<Row>& table = tables_[index(list)];
        const Route route = Domain::route(*solution_, list);
        const std::size_t n = elements.size();
        table.resize(n + 1);
        table[0] = Row{};
        for (std::size_t k = 0; k < n; ++k) {
            const Row& before = table[k];
            Row& row = table[k + 1];
            const int here = elements[k];
            const int previous = k == 0 ? -1 : elements[k - 1];
            for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
                using T = term_t<i>;
                if constexpr (!summed_detail::IsSegment<T>::value) {
                    auto& to = std::get<i>(row);
                    const auto& from = std::get<i>(before);
                    if constexpr (T::kElements) {
                        to.element = from.element + term.element(*solution_, here);
                    }
                    if constexpr (T::kLegs) {
                        if (k == 0) {
                            to.forward = {};
                            to.reverse = {};
                        } else {
                            to.forward = from.forward +
                                         term.leg(*solution_, Domain::junction(*solution_, route,
                                                                               previous, here));
                            to.reverse = from.reverse +
                                         term.leg(*solution_, Domain::junction(*solution_, route,
                                                                               here, previous));
                        }
                    }
                }
            });
        }
        // Segment terms: the list's own schedule, one walk.
        for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
            using T = term_t<i>;
            if constexpr (summed_detail::IsSegment<T>::value) {
                if (!active_[i]) return;
                auto& data = std::get<i>(segments_[index(list)]);
                data.forward.valid = false;
                data.backward.valid = false;
                data.ends_valid = false;
                data.state.resize(n);
                data.cum.resize(n + 1);
                data.cum[0] = 0;
                typename T::Acc acc = term.start(*solution_, route);
                for (std::size_t k = 0; k < n; ++k) {
                    const int previous = k == 0 ? -1 : elements[k - 1];
                    const auto leg = term.leg(
                            *solution_, Domain::junction(*solution_, route, previous, elements[k]));
                    const auto seg = term.element(*solution_, elements[k]);
                    const auto state = term.enter(*solution_, acc, leg);
                    data.state[k] = state;
                    data.cum[k + 1] = data.cum[k] + term.charge(*solution_, state, elements[k]);
                    acc = term.pass(*solution_, acc, state, seg, term.free(*solution_, seg, state));
                }
                if (n > 0) {
                    acc = term.close(*solution_, acc,
                                     term.leg(*solution_, Domain::junction(*solution_, route,
                                                                           elements[n - 1], -1)));
                }
                data.whole = acc;
            }
        });
    }

    // `exact(i)`: the summed charge of segment term i on the list.
    template <typename Exact>
    OPTIMARU_SUMMED_INLINE Levels levels_of(int list, const Sums& sums, Exact&& exact) const {
        Levels levels;
        for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
            using T = term_t<i>;
            if constexpr (summed_detail::IsSegment<T>::value) {
                if (!active_[i]) return;
                term.costs(
                        *solution_, list, std::get<i>(sums), [&] { return exact(i); },
                        [&](Level level, std::int64_t value) { levels.add(level, value); });
            } else {
                levels.add(term.level,
                           term.weight * term.cost(*solution_, list, std::get<i>(sums)));
            }
        });
        return levels;
    }

    // The summary of segment term `term` over one piece, as the route drives it.
    template <std::size_t I, typename Term>
    OPTIMARU_SUMMED_INLINE typename Term::Seg piece_segment(const Term& term, const Route& route,
                                                            const Piece& piece, bool fit) const {
        if (piece.list < 0) return term.element(*solution_, piece.begin);
        const std::vector<int>& elements = Domain::elements(*solution_, piece.list);
        const auto b = static_cast<std::size_t>(piece.begin);
        const auto e = static_cast<std::size_t>(piece.end);
        if (e - b == 1) return term.element(*solution_, elements[b]);
        if (fit) {
            const auto& data = std::get<I>(segments_[index(piece.list)]);
            if (!piece.reversed && (b == 0 || e == elements.size())) {
                if (!data.ends_valid) build_ends(term, piece.list, data);
                return b == 0 ? data.prefix[e] : data.suffix[b];
            }
            if (piece.reversed) {
                if (!data.backward.valid)
                    data.backward.build(*solution_, term, Domain::route(*solution_, piece.list),
                                        elements, true);
                return data.backward.of(*solution_, term, elements.size() - e, elements.size() - b);
            }
            if (!data.forward.valid)
                data.forward.build(*solution_, term, Domain::route(*solution_, piece.list),
                                   elements, false);
            return data.forward.of(*solution_, term, b, e);
        }
        // Legs in another profile: joined one by one in the route's.
        auto at = [&](std::size_t k) { return elements[piece.reversed ? e - 1 - (k - b) : k]; };
        typename Term::Seg seg = term.element(*solution_, at(b));
        for (std::size_t k = b + 1; k < e; ++k) {
            seg = term.join(
                    *solution_, seg,
                    term.leg(*solution_, Domain::junction(*solution_, route, at(k - 1), at(k))),
                    term.element(*solution_, at(k)));
        }
        return seg;
    }

    template <typename Term, typename Data>
    void build_ends(const Term& term, int list, const Data& data) const {
        const std::vector<int>& elements = Domain::elements(*solution_, list);
        const Route own = Domain::route(*solution_, list);
        const std::size_t n = elements.size();
        data.prefix.resize(n + 1);
        data.suffix.resize(n + 1);
        auto leg = [&](std::size_t k) {  // position k - 1 -> position k
            return term.leg(*solution_,
                            Domain::junction(*solution_, own, elements[k - 1], elements[k]));
        };
        data.prefix[1] = term.element(*solution_, elements[0]);
        for (std::size_t k = 1; k < n; ++k) {
            data.prefix[k + 1] = term.join(*solution_, data.prefix[k], leg(k),
                                           term.element(*solution_, elements[k]));
        }
        data.suffix[n - 1] = term.element(*solution_, elements[n - 1]);
        for (std::size_t k = n - 1; k-- > 0;) {
            data.suffix[k] = term.join(*solution_, term.element(*solution_, elements[k]),
                                       leg(k + 1), data.suffix[k + 1]);
        }
        data.ends_valid = true;
    }

    // What the summary pass notes per piece for a segment term's exact count:
    // the state the piece is entered in and whether its summary frees it.
    template <typename Term, bool Segment = summed_detail::IsSegment<Term>::value>
    struct PieceNotes {};
    template <typename Term>
    struct PieceNotes<Term, true> {
        typename Term::State entry[Run::kCapacity];
        bool free[Run::kCapacity];
    };
    using Notes = std::tuple<PieceNotes<Terms>...>;

    // Segment term I's summed charge on a candidate list: a walk of its state
    // through the pieces its summary does not free, leaving a forward piece
    // where the state meets the one its list has there now.
    template <std::size_t I>
    std::int64_t exact_charge(const Run& run, const Route& route, const Notes& notes) const {
        const auto& term = std::get<I>(terms_);
        const auto& note = std::get<I>(notes);
        std::int64_t charge = 0;
        for (int p = 0; p < run.count; ++p) {
            const Piece& piece = run.pieces[p];
            if (piece.end <= piece.begin || note.free[p]) continue;
            auto state = note.entry[p];
            if (piece.list < 0) {
                charge += term.charge(*solution_, state, piece.begin);
                continue;
            }
            const std::vector<int>& elements = Domain::elements(*solution_, piece.list);
            const auto b = static_cast<std::size_t>(piece.begin);
            const auto e = static_cast<std::size_t>(piece.end);
            auto at = [&](std::size_t k) { return elements[piece.reversed ? e - 1 - (k - b) : k]; };
            const bool rejoin = !piece.reversed && Domain::legs_fit(*solution_, route, piece.list);
            const auto& data = std::get<I>(segments_[index(piece.list)]);
            for (std::size_t k = b; k < e; ++k) {
                if (k > b) {
                    state = term.next(*solution_, state, at(k - 1),
                                      term.leg(*solution_, Domain::junction(*solution_, route,
                                                                            at(k - 1), at(k))),
                                      at(k));
                }
                if (rejoin && state == data.state[k]) {
                    charge += data.cum[e] - data.cum[k];
                    break;
                }
                charge += term.charge(*solution_, state, at(k));
            }
        }
        return charge;
    }

    // The summaries of one candidate list, run by run: one loop over the
    // pieces, every term inlined into it.
    // Which terms a pass computes (the others stay as they start).
    enum Pass { kAll, kSegmentsOnly, kSumsOnly };
    template <Pass Which = kAll>
    Sums sums_of(const Run& run, const Route& route, Notes& notes) const {
        Sums sums;
        for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
            if constexpr (summed_detail::IsSegment<term_t<i>>::value) {
                if (Which != kSumsOnly) std::get<i>(sums) = term.start(*solution_, route);
            }
        });
        int previous = -1;
        for (int p = 0; p < run.count; ++p) {
            const Piece& piece = run.pieces[p];
            if (piece.end <= piece.begin) continue;
            if (piece.list < 0) {
                const int element = piece.begin;
                const Junction into = Domain::junction(*solution_, route, previous, element);
                for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
                    using T = term_t<i>;
                    auto& sum = std::get<i>(sums);
                    if constexpr (summed_detail::IsSegment<T>::value) {
                        if (Which == kSumsOnly || !active_[i]) return;
                        const auto leg = term.leg(*solution_, into);
                        const auto seg = term.element(*solution_, element);
                        auto& note = std::get<i>(notes);
                        note.entry[p] = term.enter(*solution_, sum, leg);
                        note.free[p] = term.free(*solution_, seg, note.entry[p]);
                        sum = term.pass(*solution_, sum, note.entry[p], seg, note.free[p]);
                    } else if constexpr (Which != kSegmentsOnly) {
                        if constexpr (T::kElements) sum = sum + term.element(*solution_, element);
                        if constexpr (T::kLegs) sum = sum + term.leg(*solution_, into);
                    }
                });
                previous = element;
                continue;
            }
            const std::vector<int>& elements = Domain::elements(*solution_, piece.list);
            const Row* table = tables_[index(piece.list)].data();
            const auto b = static_cast<std::size_t>(piece.begin);
            const auto e = static_cast<std::size_t>(piece.end);
            const int first = elements[piece.reversed ? e - 1 : b];
            const int last = elements[piece.reversed ? b : e - 1];
            const Junction into = Domain::junction(*solution_, route, previous, first);
            const bool fit = e - b < 2 || Domain::legs_fit(*solution_, route, piece.list);
            for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
                using T = term_t<i>;
                auto& sum = std::get<i>(sums);
                if constexpr (summed_detail::IsSegment<T>::value) {
                    if (Which == kSumsOnly || !active_[i]) return;
                    const auto leg = term.leg(*solution_, into);
                    const auto seg = piece_segment<i>(term, route, piece, fit);
                    auto& note = std::get<i>(notes);
                    note.entry[p] = term.enter(*solution_, sum, leg);
                    note.free[p] = term.free(*solution_, seg, note.entry[p]);
                    sum = term.pass(*solution_, sum, note.entry[p], seg, note.free[p]);
                } else if constexpr (Which != kSegmentsOnly) {
                    const auto& hi = std::get<i>(table[e]);
                    if constexpr (T::kElements) {
                        sum = sum + hi.element - std::get<i>(table[b]).element;
                    }
                    if constexpr (T::kLegs) {
                        sum = sum + term.leg(*solution_, into);
                        if (fit) {
                            const auto& lo = std::get<i>(table[b + 1]);
                            sum = sum + (piece.reversed ? hi.reverse - lo.reverse
                                                        : hi.forward - lo.forward);
                        } else {
                            for (std::size_t k = b + 1; k < e; ++k) {
                                const int a = elements[piece.reversed ? k : k - 1];
                                const int c = elements[piece.reversed ? k - 1 : k];
                                sum = sum + term.leg(*solution_,
                                                     Domain::junction(*solution_, route, a, c));
                            }
                        }
                    }
                }
            });
            previous = last;
        }
        if (previous >= 0) {
            const Junction out = Domain::junction(*solution_, route, previous, -1);
            for_each_term([&](auto i, const auto& term) OPTIMARU_SUMMED_INLINE {
                using T = term_t<i>;
                auto& sum = std::get<i>(sums);
                if constexpr (summed_detail::IsSegment<T>::value) {
                    if (Which == kSumsOnly || !active_[i]) return;
                    sum = term.close(*solution_, sum, term.leg(*solution_, out));
                } else if constexpr (T::kLegs && Which != kSegmentsOnly) {
                    sum = sum + term.leg(*solution_, out);
                }
            });
        }
        return sums;
    }

    Score preview(const Run* runs, int count) const {
        const bool segments_on = any_segment_active();
        Levels total = total_;
        for (int r = 0; r < count; ++r) {
            const Route route = Domain::route(*solution_, runs[r].list);
            total -= cached_[index(runs[r].list)];
            Notes notes;
            const Sums sums = segments_on ? sums_of<kAll>(runs[r], route, notes)
                                          : sums_of<kSumsOnly>(runs[r], route, notes);
            total += levels_of(runs[r].list, sums, [&](auto i) {
                return exact_charge<decltype(i)::value>(runs[r], route, notes);
            });
        }
        return Domain::score(total.hard, total.medium, total.soft);
    }

    std::tuple<Terms...> terms_;
    bool active_[sizeof...(Terms)] = {};
    Solution* solution_ = nullptr;
    std::vector<std::vector<Row>> tables_;  // per list
    std::vector<Segments> segments_;        // per list
    std::vector<Sums> whole_;               // per list: the summaries of the list as it is
    std::vector<Levels> cached_;            // per list: its weighted costs
    Levels total_;
};

}  // namespace optimaru

#undef OPTIMARU_SUMMED_INLINE

#endif  // OPTIMARU_SCORE_SUMMED_SEQUENCE_OBJECTIVE_HPP
