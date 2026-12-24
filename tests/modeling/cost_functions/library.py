"""One use at least of every method of a list, a dict and a set, and of every function of the standard library, that
the compiler writes in C++."""

import bisect
import collections
import datetime
import functools
import heapq
import itertools
import math
import operator
import random
import statistics

from . import MEMBERS, Cases

cases = Cases(__name__)
rng = random.Random(8)
WEIGHT = [rng.randint(1, 30) for _ in range(MEMBERS)]
PRICE = [round(rng.uniform(0.1, 9.0), 2) for _ in range(MEMBERS)]
GROUP = [rng.randrange(5) for _ in range(MEMBERS)]
NAME = [f"n{group}" for group in GROUP]
SPARE = [None if weight % 3 == 0 else weight for weight in WEIGHT]
SKILLS = [frozenset(rng.sample("abcdef", rng.randint(0, 4))) for _ in range(MEMBERS)]
DAY = [datetime.date(2030, 1, 1) + datetime.timedelta(days=rng.randrange(9)) for _ in range(MEMBERS)]


def spread(values):
    """A number that tells the order of the values."""
    total = 0
    for value in values:
        total = (total * 31 + value) % 1000003
    return total


# -- lists ------------------------------------------------------------------------------------------------------------


@cases.add
def list_insert(unit, members):
    row = []
    for i in members:
        row.insert(WEIGHT[i] % (len(row) + 2) - 1, i)
    return spread(row)


@cases.add
def list_remove(unit, members):
    row = [GROUP[i] for i in members]
    if 3 in row:
        row.remove(3)
    row.reverse()
    return spread(row)


@cases.add
def list_remove_what_is_not_there(unit, members):
    row = [GROUP[i] for i in members]
    row.remove(unit)
    return spread(row)


@cases.add
def list_clear(unit, members):
    row, most = [], 0
    for i in members:
        row.append(WEIGHT[i])
        if sum(row) > 40:
            row.clear()
        most = max(most, len(row))
    return most


@cases.add
def list_copy(unit, members):
    row = [WEIGHT[i] for i in members]
    other = row.copy()
    other.sort(reverse=True)
    return spread(row) - spread(other)


@cases.add
def list_index_and_count(unit, members):
    row = [GROUP[i] for i in members]
    return row.index(2) * 10 + row.count(2) if 2 in row else -1


@cases.add
def list_delete(unit, members):
    row = [WEIGHT[i] for i in members]
    while len(row) > 3:
        del row[len(row) // 2]
    return spread(row)


@cases.add
def list_pop_from_the_front(unit, members):
    row, total = [WEIGHT[i] for i in members], 0
    while row:
        total += row.pop(0) * len(row)
    return total


@cases.add
def list_place_from_the_end(unit, members):
    row = [WEIGHT[i] for i in members]
    row[-1] += 5
    row[-len(row)] -= 2
    return spread(row)


@cases.add
def slices_backwards(unit, members):
    row = [WEIGHT[i] for i in members]
    return spread(row[::-1]) + spread(row[-2::-2]) + spread(row[1:-1])


# -- dicts ------------------------------------------------------------------------------------------------------------


@cases.add
def dict_keys(unit, members):
    load = {}
    for i in members:
        load[GROUP[i]] = load.get(GROUP[i], 0) + WEIGHT[i]
    return spread(load.keys()) + spread(load.values())


@cases.add
def dict_update(unit, members):
    load = {GROUP[i]: WEIGHT[i] for i in members}
    load.update({GROUP[i]: 1 for i in members if WEIGHT[i] > 15})
    load.update((k, 2) for k in range(unit))
    return spread(load.values())


@cases.add
def dict_copy_and_delete(unit, members):
    load = {GROUP[i]: WEIGHT[i] for i in members}
    other = load.copy()
    if 1 in other:
        del other[1]
    return sum(load.values()) - sum(other.values()) + len(other)


@cases.add
def dict_delete_what_is_not_there(unit, members):
    load = {GROUP[i]: WEIGHT[i] for i in members}
    del load[unit]
    return sum(load.values())


@cases.add
def dict_clear(unit, members):
    seen, runs = {}, 0
    for i in members:
        if GROUP[i] in seen:
            runs += len(seen)
            seen.clear()
        seen[GROUP[i]] = i
    return runs


@cases.add
def counter_update(unit, members):
    count = collections.Counter()
    count.update(GROUP[i] for i in members)
    count.update(GROUP[i] for i in members if WEIGHT[i] > 10)
    return sum(n * n for n in count.values())


@cases.add
def counter_subtract(unit, members):
    count = collections.Counter(GROUP[i] for i in members)
    count.subtract([0, 1, 1, 2])
    return sum(abs(n) for n in count.values()) + count.total()


@cases.add
def counter_in_place(unit, members):
    count = collections.Counter()
    for i in members:
        count[NAME[i]] += 1
        count["all"] += WEIGHT[i]
    return count["all"] + count["n1"] * 100 + count["nobody"]


@cases.add
def defaultdict_of_every_kind(unit, members):
    rows, seen = collections.defaultdict(list), collections.defaultdict(set)
    much, yes = collections.defaultdict(float), collections.defaultdict(bool)
    for i in members:
        rows[GROUP[i]].append(WEIGHT[i])
        seen[GROUP[i]].add(WEIGHT[i] % 4)
        much[GROUP[i]] += PRICE[i]
        yes[GROUP[i]] |= WEIGHT[i] > 20
    return sum(max(row) * len(seen[k]) + much[k] + yes[k] for k, row in rows.items())


@cases.add
def fromkeys(unit, members):
    once = dict.fromkeys(GROUP[i] for i in members)
    return spread(once) + len(dict.fromkeys(members, 3))


DUE = {k: k * k for k in range(-3, 40)}


@cases.add
def looked_up_with_a_computed_int(unit, members):
    return DUE[sum(WEIGHT[i] for i in members) - 3]


@cases.add
def computed_int_among_data(unit, members):
    return 5 if sum(WEIGHT[i] for i in members) in {3, 9, 27, 30} else len(members)


# -- sets -------------------------------------------------------------------------------------------------------------


@cases.add
def set_remove(unit, members):
    seen = {GROUP[i] for i in members}
    if unit in seen:
        seen.remove(unit)
    return spread(seen)


@cases.add
def set_remove_what_is_not_there(unit, members):
    seen = {GROUP[i] for i in members}
    seen.remove(4)
    return spread(seen)


@cases.add
def set_pop(unit, members):
    seen, total = {WEIGHT[i] for i in members}, 0
    while len(seen) > 2:
        total = total * 7 % 1009 + seen.pop()
    return total


@cases.add
def set_update_with_several(unit, members):
    seen = {WEIGHT[i] for i in members}
    seen.update([1, 2, 3], {GROUP[i] for i in members})
    seen.difference_update([2, 4, 6])
    return spread(seen)


@cases.add
def set_copy(unit, members):
    seen = {WEIGHT[i] for i in members}
    other = seen.copy()
    other.add(99)
    other.discard(5)
    return spread(seen) - spread(other)


@cases.add
def set_union(unit, members):
    light = {WEIGHT[i] for i in members if WEIGHT[i] < 18}
    return spread(light.union({WEIGHT[i] for i in members if WEIGHT[i] > 9}))


@cases.add
def set_intersection(unit, members):
    light = {WEIGHT[i] for i in members if WEIGHT[i] < 18}
    return spread(light.intersection({WEIGHT[i] for i in members if WEIGHT[i] > 9}))


@cases.add
def set_difference(unit, members):
    light = {WEIGHT[i] for i in members if WEIGHT[i] < 18}
    return spread(light.difference({WEIGHT[i] for i in members if WEIGHT[i] > 9}))


@cases.add
def set_symmetric_difference(unit, members):
    light = {WEIGHT[i] for i in members if WEIGHT[i] < 18}
    return spread(light.symmetric_difference({WEIGHT[i] for i in members if WEIGHT[i] > 9}))


@cases.add
def set_that_loses_and_gains(unit, members):
    """A new key takes the place of one that was taken out, which decides the order."""
    kept, total = set(), 0
    for i in members:
        if WEIGHT[i] % 3 and WEIGHT[i] - 1 in kept:
            kept.discard(WEIGHT[i] - 1)
        elif len(kept) > 3:
            kept.remove(min(kept))
        kept.add(WEIGHT[i])
        total += spread(kept)
    return total


@cases.add
def set_methods_of_lists(unit, members):
    seen = {GROUP[i] for i in members}
    return spread(seen.union([7, 1])) + spread(seen.intersection([1, 2])) + spread(seen.difference([0]))


@cases.add
def set_tests(unit, members):
    seen = {GROUP[i] for i in members}
    some = {GROUP[i] for i in members[:2]}
    return some.issubset(seen) + 2 * some.issuperset(seen) + 4 * seen.isdisjoint({unit}) + 8 * (some < seen)


@cases.add
def set_comparisons(unit, members):
    first, last = {GROUP[i] for i in members[:3]}, {GROUP[i] for i in members[-3:]}
    return (first == last) + 2 * (first != last) + 4 * (first >= last) + 8 * (first > last) + 16 * (first <= last)


@cases.add
def set_operators_in_place(unit, members):
    seen = set()
    for i in members:
        seen |= {WEIGHT[i], GROUP[i]}
        seen ^= {WEIGHT[i] // 2, 3}
        seen -= {GROUP[i]}
    seen &= set(range(20))
    return spread(seen)


@cases.add
def sets_of_the_data(unit, members):
    known = set()
    for i in members:
        known |= SKILLS[i]
    missing = {"a", "b", "e"} - known
    return len(missing) * 10 + len(known ^ {"a", "f"})


# -- built-in functions -----------------------------------------------------------------------------------------------


@cases.add
def bool_of_a_value(unit, members):
    total = sum(WEIGHT[i] for i in members)
    return bool(total % 5) + bool(members) + bool(total - 30.0)


@cases.add
def divmod_of_ints(unit, members):
    whole, rest = divmod(sum(WEIGHT[i] for i in members) - 50, 7)
    return whole * 100 + rest


@cases.add
def divmod_of_floats(unit, members):
    whole, rest = divmod(sum(PRICE[i] for i in members) - 20, 2.5)
    return whole * 100 + rest


@cases.add
def pow_of_two(unit, members):
    total = sum(WEIGHT[i] for i in members)
    return pow(total, 2) + pow(total + 1, 0.5)


@cases.add
def product_of_numbers(unit, members):
    return math.prod(PRICE[i] / 5 for i in members) + math.prod([WEIGHT[i] % 3 + 1 for i in members[:9]], start=2)


@cases.add
def reversed_list(unit, members):
    row = [WEIGHT[i] for i in members]
    return spread(reversed(row)) + spread(reversed(members)) + spread(reversed(range(len(row))))


@cases.add
def filtered(unit, members):
    return spread(filter(lambda i: WEIGHT[i] > 10, members)) + sum(filter(None, (WEIGHT[i] % 4 for i in members)))


@cases.refused("read more than once", at="rest = iter")
def iterators(unit, members):
    rest = iter(members)
    first = next(rest, None)
    return 0 if first is None else sum(WEIGHT[i] * WEIGHT[first] for i in rest)


@cases.add
def enumerated_from_one(unit, members):
    return sum(place * WEIGHT[i] for place, i in enumerate(members, start=1))


@cases.add
def rounded(unit, members):
    total = sum(PRICE[i] for i in members)
    return round(total) + round(total, 1) + round(sum(WEIGHT[i] for i in members), 2)


@cases.add
def least_of_nothing(unit, members):
    return min(WEIGHT[i] for i in members) + max(members, key=lambda i: (PRICE[i], i))


@cases.add
def a_tuple_and_a_frozenset(unit, members):
    row = tuple(WEIGHT[i] for i in members)
    return (row == tuple(sorted(row))) + len(frozenset(row))


# -- math -------------------------------------------------------------------------------------------------------------


@cases.add
def truncated(unit, members):
    total = sum(PRICE[i] for i in members) - 12.5
    return math.trunc(total) * 100 + math.floor(total) * 10 + math.ceil(total) + math.fabs(total) + int(total)


@cases.add
def what_a_number_is(unit, members):
    total = sum(PRICE[i] for i in members)
    ratio = math.inf if total > 40 else total
    return math.isinf(ratio) + 2 * math.isnan(ratio - ratio) + 4 * math.isfinite(ratio)


@cases.add
def close_to(unit, members):
    total = sum(PRICE[i] for i in members)
    return math.isclose(total, round(total), abs_tol=0.2) + 2 * math.isclose(total, 20, rel_tol=0.1)


@cases.add
def angles(unit, members):
    total = sum(PRICE[i] for i in members)
    return math.degrees(total) + math.radians(total)


@cases.add
def functions_of_c(unit, members):
    x = sum(PRICE[i] for i in members) / 40
    return math.sqrt(x) + math.exp(-x) + math.log1p(x) + math.sin(x) + math.atan2(x, 2) + math.copysign(x, -1)


@cases.add
def log_of_nothing(unit, members):
    return math.log(sum(PRICE[i] for i in members)) + math.log(sum(WEIGHT[i] for i in members), 2)


# -- itertools, functools, operator -----------------------------------------------------------------------------------


@cases.add
def permutations(unit, members):
    return sum(WEIGHT[a] * GROUP[b] for a, b in itertools.permutations(members[:5], 2))


@cases.add
def combinations(unit, members):
    return sum(abs(WEIGHT[a] - WEIGHT[b]) for a, b in itertools.combinations(members, 2))


@cases.add
def product_of_rows(unit, members):
    return sum(GROUP[a] == GROUP[b] for a, b in itertools.product(members[:4], members[-4:]))


@cases.add
def chained(unit, members):
    rows = [[i, WEIGHT[i]] for i in members]
    return spread(itertools.chain.from_iterable(rows)) + spread(itertools.chain(members, [1, 2], members[:1]))


@cases.add
def groups(unit, members):
    return max((len(list(row)) for _, row in itertools.groupby(members, key=lambda i: GROUP[i])), default=0)


@cases.add
def some_of_them(unit, members):
    begin = itertools.takewhile(lambda i: WEIGHT[i] < 25, members)
    return spread(begin) + spread(itertools.islice(members, 1, 6, 2)) + spread(itertools.islice(members, 3))


@cases.add
def running_totals(unit, members):
    return sum(itertools.accumulate(WEIGHT[i] for i in members))


@cases.refused("accumulate with a function", at="return")
def highest_so_far(unit, members):
    return sum(itertools.accumulate((WEIGHT[i] for i in members), max))


@cases.add
def starmapped(unit, members):
    return sum(itertools.starmap(operator.mul, ((WEIGHT[i], GROUP[i]) for i in members)))


@cases.add
def neighbours(unit, members):
    return sum(operator.ne(GROUP[a], GROUP[b]) for a, b in itertools.pairwise(members))


@cases.add
def reduced(unit, members):
    return functools.reduce(lambda total, i: total * 3 % 1009 + WEIGHT[i], members, 1)


@cases.add
def reduced_with_an_operator(unit, members):
    return functools.reduce(operator.add, [WEIGHT[i] for i in members])


# -- heapq, bisect, statistics ----------------------------------------------------------------------------------------


@cases.add
def heap_of_machines(unit, members):
    free = [0, 0, 0]
    for i in members:
        heapq.heapreplace(free, free[0] + WEIGHT[i])
    heapq.heappush(free, 7)
    return heapq.heappushpop(free, 9) + max(free) * 100 + heapq.heappop(free)


@cases.add
def heapified(unit, members):
    row = [(PRICE[i], i) for i in members]
    heapq.heapify(row)
    return heapq.heappop(row)[1] * 100 + len(row)


@cases.add
def smallest_and_largest(unit, members):
    return spread(heapq.nsmallest(3, (WEIGHT[i] for i in members))) - spread(
        heapq.nlargest(2, members, key=lambda i: (WEIGHT[i], i))
    )


@cases.add
def sorted_insertion(unit, members):
    row, total = [], 0
    for i in members:
        total += bisect.bisect_left(row, WEIGHT[i]) * 3 + bisect.bisect_right(row, WEIGHT[i])
        bisect.insort(row, WEIGHT[i])
    bisect.insort_left(row, 12)
    return total + spread(row)


STEPS = [0, 20, 60, 150]


@cases.add
def tariff(unit, members):
    return bisect.bisect_right(STEPS, sum(WEIGHT[i] for i in members)) * 10


@cases.add(close=True)
def statistics_of_floats(unit, members):
    row = [PRICE[i] for i in members]
    return statistics.fmean(row) + statistics.pstdev(row) + statistics.pvariance(row)


@cases.add(close=True)
def statistics_of_ints(unit, members):
    row = [WEIGHT[i] for i in members]
    return statistics.mean(row) + statistics.stdev(row) + statistics.variance(row)


# -- None, a number or an object --------------------------------------------------------------------------------------


@cases.add
def none_or_a_large_number(unit, members):
    last, total = None, 0
    for i in members:
        if last is not None:
            total += last - WEIGHT[i]
        last = None if WEIGHT[i] > 24 else (last or 0) * 7 + WEIGHT[i]
    return total + (last == 13)


@cases.add
def none_or_a_float(unit, members):
    best = None
    for i in members:
        if best is None or PRICE[i] / 3 < best:
            best = PRICE[i] / 3
    return 0 if best is None else best


@cases.add
def two_that_can_be_none(unit, members):
    before = last = None
    same = 0
    for i in members:
        before, last = last, SPARE[i]
        same += before == last
    return same


@cases.add
def none_in_arithmetic(unit, members):
    return sum(SPARE[i] for i in members)


@cases.add
def dates(unit, members):
    if not members:
        return 0
    first, last = min(DAY[i] for i in members), max(DAY[i] for i in members)
    return (last - first).days


@cases.add
def for_and_while_with_else(unit, members):
    for i in members:
        if WEIGHT[i] > 28:
            break
    else:
        return len(members)
    n = 0
    while n < len(members):
        if GROUP[members[n]] == unit:
            break
        n += 1
    else:
        n = 100
    return n


@cases.add
def imports_of_its_own(unit, members):
    import math as m
    from operator import sub

    return sub(m.floor(sum(PRICE[i] for i in members)), 3)


@cases.add
def functions_of_its_own(unit, members):
    def late(i, factor=2):
        if WEIGHT[i] < 10:
            return 0
        return (WEIGHT[i] - 10) * factor

    def nothing(i):
        pass

    return sum(late(i) + late(i, factor=1) for i in members if nothing(i) is None)


@cases.add
def signs_of_numbers(unit, members):
    total = sum(WEIGHT[i] for i in members)
    return -total + ~total + +total + -(total / 4) + -(total > 9) + ~GROUP[0]


# -- what is refused --------------------------------------------------------------------------------------------------


@cases.refused("`~` of a float", at="return")
def inverted_float(unit, members):
    return ~sum(PRICE[i] / 3 for i in members)


@cases.refused("`with`", at="with open")
def with_a_context(unit, members):
    with open("costs.txt") as file:
        return len(file.read())


@cases.refused("an import that fails", at="import no_such")
def an_import_that_fails(unit, members):
    import no_such_module_of_mine

    return no_such_module_of_mine.cost(members)


@cases.refused("a Counter that is updated with a dict", at="count.update")
def counter_updated_with_a_dict(unit, members):
    count = collections.Counter(GROUP[i] for i in members)
    count.update({GROUP[i]: 2 for i in members})
    return count[1]


@cases.refused("`**` in a dict", at="return")
def two_dicts_in_one(unit, members):
    return len({**{i: 1 for i in members}, 3: 4})


@cases.refused("a defaultdict of something else", at="load =")
def defaultdict_of_a_function(unit, members):
    load = collections.defaultdict(lambda: 5)
    for i in members:
        load[GROUP[i]] += 1
    return sum(load.values())
