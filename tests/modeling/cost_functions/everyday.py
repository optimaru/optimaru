"""How costs are written: loops and comprehensions over the caller's lists, dicts, dates and classes."""

import collections
import functools
import heapq
import itertools
import math
import operator
import random
from collections import Counter, defaultdict, deque
from dataclasses import dataclass, field
from datetime import date, datetime, timedelta
from enum import Enum, IntEnum
from fractions import Fraction
from typing import NamedTuple

from . import MEMBERS, UNITS, Cases

cases = Cases(__name__)
rng = random.Random(3)
WEIGHT = [rng.randint(1, 30) for _ in range(MEMBERS)]
PRICE = [round(rng.uniform(0, 9), 3) for _ in range(MEMBERS)]
GROUP = [rng.randrange(4) for _ in range(MEMBERS)]
FAR = [[abs(a - b) * 2 + (a * b) % 3 for b in range(MEMBERS)] for a in range(MEMBERS)]
NAME = [f"item-{i}" for i in range(MEMBERS)]
PLACE = [(rng.uniform(0, 12), rng.uniform(0, 12)) for _ in range(MEMBERS)]


class Ward(Enum):
    MEDICINE = "medicine"
    SURGERY = "surgery"


class Rank(IntEnum):
    JUNIOR = 1
    SENIOR = 2


@dataclass
class Shift:
    start: datetime
    hours: float
    ward: Ward
    needs: set[str] = field(default_factory=set)

    @property
    def end(self) -> datetime:
        return self.start + timedelta(hours=self.hours)

    def overlaps(self, other: "Shift") -> bool:
        return self.start < other.end and other.start < self.end


class Nurse(NamedTuple):
    name: str
    rank: Rank
    skills: frozenset
    hours: float = 38.5


SHIFTS = [
    Shift(
        datetime(2027, 3, 1) + timedelta(days=rng.randrange(14), hours=rng.choice([6.5, 14, 21.5])),
        rng.choice([8, 8.0, 9.5]),
        rng.choice(list(Ward)),
        set(rng.sample(["lifting", "wounds", "infusions"], rng.randint(0, 2))),
    )
    for _ in range(MEMBERS)
]
NURSES = [
    Nurse(name, rng.choice(list(Rank)), frozenset(rng.sample(["lifting", "wounds", "infusions"], 2)))
    for name in ("Alva", "Bram", "Cleo", "Dina", "Egon")
]
ORDERS = [
    {"weight": rng.randint(1, 9), "due": date(2027, 3, rng.randint(1, 28)), "tags": rng.sample("abcd", 2)}
    | ({"fragile": True} if rng.random() < 0.3 else {})
    for _ in range(MEMBERS)
]
DRIVE = {(a, b): abs(a - b) * 1.5 for a in range(MEMBERS) for b in range(MEMBERS) if (a + b) % 5}
CLOSED = {(rng.randrange(MEMBERS), rng.randrange(UNITS)) for _ in range(20)}
LIMIT = {0: 60, 1: 80, 3: 45}


# -- loops, sums and conditions ------------------------------------------------------------------


@cases.add
def over_capacity(unit, members):
    return max(0, sum(WEIGHT[i] for i in members) - 60)


@cases.add
def squared_over_capacity(unit, members):
    load = sum(WEIGHT[i] for i in members)
    return (load - 60) ** 2 if load > 60 else 0


@cases.add
def members_and(unit, members):
    if members and members[0] == 3:
        return 5
    return 1


@cases.add
def members_or(unit, members):
    if not members or members[0] > 3 and len(members) > 2:
        return 5
    return 1


@cases.add
def not_both(unit, members):
    return 0 if not (members and WEIGHT[members[0]] > 5) else len(members)


@cases.add
def choice(unit, members):
    return 3 if members and WEIGHT[members[-1]] > 10 else 0


@cases.add
def conditions_in_a_comprehension(unit, members):
    return sum(1 for i in members if members and WEIGHT[i] and PRICE[i] > 2)


@cases.add
def conditions_with_calls(unit, members):
    return sum(
        1
        for i in members
        if members
        and (sum(FAR[i][j] for j in members) > 100 or not any(GROUP[j] == 1 for j in members))
        and members[-1] != i
    )


@cases.add
def while_loop(unit, members):
    row = [WEIGHT[i] for i in members]
    taken = 0
    while row and row[-1] > 5:
        row.pop()
        taken += 1
    return taken + len(row)


@cases.add
def early_returns(unit, members):
    if not members:
        return 0
    if len(members) == 1:
        return WEIGHT[members[0]]
    first, *rest = members
    return WEIGHT[first] + sum(FAR[a][b] for a, b in zip([first] + rest, rest))


@cases.add
def loop_with_an_else(unit, members):
    for i in members:
        if WEIGHT[i] > 28:
            break
    else:
        return 7
    return i


@cases.add
def nested_loops_left_early(unit, members):
    found = 0
    for i in members:
        for j in members:
            if FAR[i][j] > 30:
                break
            if GROUP[j] == GROUP[i]:
                continue
            found += 1
    return found


@cases.add
def running_maximum(unit, members):
    clock = late = 0
    for i in members:
        clock = max(clock, WEIGHT[i]) + PRICE[i]
        late += max(0, clock - 40)
    return late


@cases.add
def infinity_as_a_start(unit, members):
    best = float("inf")
    for i in members:
        best = min(best, WEIGHT[i])
    return 0 if best == float("inf") else best


@cases.add
def none_as_a_start(unit, members):
    before, total = None, 0
    for i in members:
        if before is not None and GROUP[before] != GROUP[i]:
            total += 3
        before = i
    return total


@cases.add
def by_index(unit, members):
    total = 0
    for k in range(1, len(members)):
        total += FAR[members[k - 1]][members[k]]
    return total


@cases.add
def there_and_back(unit, members):
    return sum(FAR[members[k]][members[(k + 1) % len(members)]] for k in range(len(members)))


@cases.add
def negative_places(unit, members):
    last = WEIGHT[members[-1]] if members else 0
    return sum(WEIGHT[i - 1] - WEIGHT[-i] for i in members) + last + sum(members[-3:])


@cases.add
def slices(unit, members):
    return sum(members[1:3]) - sum(members[::2]) + sum(members[::-1][:2]) + len(members[:-1])


@cases.add
def bools_added(unit, members):
    return sum(WEIGHT[i] > 10 for i in members) + (len(members) > 5) * 3


@cases.add
def any_and_all(unit, members):
    return 10 * any(WEIGHT[i] > 25 for i in members) + 5 * all(GROUP[i] == GROUP[members[0]] for i in members)


@cases.add
def any_of_conditions(unit, members):
    return any(members and WEIGHT[i] > 20 for i in members) + 2 * all(WEIGHT[i] < 25 or GROUP[i] for i in members)


@cases.add
def chained_comparisons(unit, members):
    return sum(1 for i in members if 3 <= WEIGHT[i] < 20) + (0 < len(members) < sum(WEIGHT[i] for i in members) < 100)


@cases.add
def assertion(unit, members):
    assert all(0 <= i < MEMBERS for i in members), f"bad members {members}"
    return len(members)


@cases.add
def raises(unit, members):
    if len(members) > 12:
        raise ValueError(f"too many: {members}")
    return len(members)


# -- sorting, sets and dicts ---------------------------------------------------------------------


@cases.add
def gaps_between_sorted(unit, members):
    days = sorted(WEIGHT[i] for i in members)
    return sum(1 for a, b in zip(days, days[1:]) if b - a < 2)


@cases.add
def sorted_by_a_tuple(unit, members):
    order = sorted(members, key=lambda i: (GROUP[i], -WEIGHT[i]))
    return sum(k * WEIGHT[i] for k, i in enumerate(order))


@cases.add
def sorted_backwards(unit, members):
    order = sorted(members, key=lambda i: PRICE[i], reverse=True)
    row = [WEIGHT[i] for i in members]
    row.sort(key=lambda w: w % 5)
    return sum(k * i for k, i in enumerate(order)) + sum(k * w for k, w in enumerate(row))


@cases.add
def distinct(unit, members):
    return len(set(GROUP[i] for i in members)) - 1 if members else 0


@cases.add
def set_operations(unit, members):
    groups = {GROUP[i] for i in members}
    return (
        100 * len(groups & {1, 2}) + 10 * len(groups | {7}) + len(groups - {0}) + (groups <= {0, 1, 2}) + (3 in groups)
    )


@cases.add
def lists_by_group(unit, members):
    by = {}
    for i in members:
        by.setdefault(GROUP[i], []).append(WEIGHT[i])
    return sum(max(row) - min(row) for row in by.values())


@cases.add
def defaultdict_of_lists(unit, members):
    by = defaultdict(list)
    for i in members:
        by[GROUP[i]].append(i)
    return sum(len(row) ** 2 for row in by.values() if len(row) > 1)


@cases.add
def defaultdict_is_filled_by_a_look(unit, members):
    by = defaultdict(int)
    for i in members:
        by[GROUP[i]]
    return len(by) * 100 + sum(by.values())


@cases.add
def counter(unit, members):
    count = Counter(GROUP[i] for i in members)
    return sum(n * (n - 1) // 2 for n in count.values()) + count[9]


@cases.add
def most_common(unit, members):
    if not members:
        return 0
    count = Counter(GROUP[i] for i in members)
    return count.most_common(1)[0][1] * 10 + count.most_common()[-1][0]


@cases.add
def largest_by_get(unit, members):
    if not members:
        return 0
    load = {}
    for i in members:
        load[GROUP[i]] = load.get(GROUP[i], 0) + WEIGHT[i]
    return max(load, key=load.get) + min(load.values())


@cases.add
def distinct_in_order(unit, members):
    return sum(k * g for k, g in enumerate(dict.fromkeys(GROUP[i] for i in members)))


@cases.add
def distinct_with_a_set_beside(unit, members):
    met = set()
    return sum(k * g for k, g in enumerate([GROUP[i] for i in members if not (GROUP[i] in met or met.add(GROUP[i]))]))


@cases.add
def runs(unit, members):
    return max((len(list(run)) for _, run in itertools.groupby(GROUP[i] for i in members)), default=0)


# -- the caller's own data -----------------------------------------------------------------------


@cases.add(lists=False)
def rest_between_shifts(nurse, shifts):
    mine = sorted((SHIFTS[s] for s in shifts), key=lambda shift: shift.start)
    points = 0
    for before, after in zip(mine, mine[1:]):
        rest = (after.start - before.end).total_seconds() / 3600
        if rest < 11:
            points += 11 - rest
    return points


@cases.add(lists=False)
def contract_hours(nurse, shifts):
    worked = sum((SHIFTS[s].end - SHIFTS[s].start).total_seconds() / 3600 for s in shifts)
    return abs(worked - NURSES[nurse].hours) * NURSES[nurse].rank


@cases.add(lists=False)
def days_in_a_row(nurse, shifts):
    days = {SHIFTS[s].start.date() for s in shifts}
    cost = run = 0
    for n in range(14):
        today = date(2027, 3, 1) + timedelta(days=n)
        run = run + 1 if today in days else 0
        cost += 3 * (run > 5) + (today.weekday() == 5 and (today in days) != (today + timedelta(days=1) in days))
    return cost


@cases.add(lists=False)
def overlapping_shifts(nurse, shifts):
    return sum(SHIFTS[a].overlaps(SHIFTS[b]) for a, b in itertools.combinations(shifts, 2))


@cases.add(lists=False)
def skills_missing(nurse, shifts):
    return sum(len(SHIFTS[s].needs - NURSES[nurse].skills) for s in shifts)


@cases.add(lists=False)
def wards_and_ranks(nurse, shifts):
    wards = {SHIFTS[s].ward for s in shifts}
    alone = NURSES[nurse].rank is Rank.JUNIOR and Ward.SURGERY in wards
    return len(wards) + 10 * alone + sum(SHIFTS[s].ward.value.startswith("med") for s in shifts)


@cases.add
def dicts_in_a_list(unit, members):
    return sum(ORDERS[i]["weight"] * (2 if ORDERS[i].get("fragile") else 1) for i in members)


@cases.add
def tags_in_common(unit, members):
    return sum(any(tag in ORDERS[b]["tags"] for tag in ORDERS[a]["tags"]) for a, b in zip(members, members[1:]))


@cases.add
def days_late(unit, members):
    day, late = date(2027, 3, 1), 0
    for i in members:
        late += max((day + timedelta(days=WEIGHT[i]) - ORDERS[i]["due"]).days, 0)
    return late


@cases.add
def pairs_as_keys(unit, members):
    return sum(DRIVE.get((a, b), 40) for a, b in zip(members, members[1:]))


@cases.add
def pairs_in_a_set(unit, members):
    return sum((i, unit) in CLOSED for i in members)


@cases.add
def value_or_default(unit, members):
    return max(0, sum(WEIGHT[i] for i in members) - (LIMIT.get(unit) or 30))


@cases.add
def names_compared(unit, members):
    return sum(1 for i in members if NAME[i].endswith("3") or NAME[i] in ("item-1", "item-12"))


@cases.add
def name_made_of_a_unit(unit, members):
    return 1 if f"item-{unit}" in NAME and members else 0


@cases.add
def distance_between_points(unit, members):
    return sum(math.dist(PLACE[a], PLACE[b]) for a, b in zip(members, members[1:]))


@cases.add
def points_unpacked(unit, members):
    total, (x, y) = 0.0, (6.0, 6.0)
    for i in members:
        (a, b) = PLACE[i]
        total += math.hypot(a - x, b - y)
        x, y = a, b
    return total


@cases.add
def tuples_compared(unit, members):
    return sum(1 for i in members if (WEIGHT[i], GROUP[i]) > (12, 1)) + ((len(members), unit) in [(3, 1), (2, 0)])


BEST = [(rng.randint(0, 4), rng.uniform(0, 4)) for _ in range(UNITS)]


@cases.add
def tuple_compared_with_a_row(unit, members):
    return 1 if (len(members), 0.5 * sum(members)) >= BEST[unit] else 0


# -- helper functions ----------------------------------------------------------------------------


def leg(a, b, *, factor=1.5):
    """A helper with a default, called by several."""
    if a == b:
        return 0
    return FAR[a][b] * factor


@cases.add
def helper(unit, members):
    return sum(leg(a, b) for a, b in zip(members, members[1:])) + sum(leg(0, i, factor=2) for i in members[:1])


def total_and_count(values):
    total = 0
    for value in values:
        total += value
    return total, len(values)


@cases.add
def helper_with_two_answers(unit, members):
    total, count = total_and_count([PRICE[i] for i in members])
    return total / count if count else 0


@cases.add
def function_inside(unit, members):
    def cost(i, j):
        return FAR[i][j] if GROUP[i] != GROUP[j] else 0

    return sum(cost(i, j) for i, j in itertools.combinations(members, 2))


@cases.add
def function_inside_reads_what_changes(unit, members):
    load = 0

    def left(limit):
        room = limit - load
        return room if room > 0 else 0

    total = 0
    for i in members:
        total += left(WEIGHT[i] * 3)
        load += WEIGHT[i]
    return total


@cases.add
def function_inside_reads_an_argument_that_changes(unit, members):
    def price(i):
        value = PRICE[i]
        return value * unit

    total = 0.0
    for i in members:
        unit = (unit + WEIGHT[i]) % 4
        total += price(i)
    return total


@cases.add
def function_inside_with_a_name_of_the_outer_one(unit, members):
    n = 3

    def twice(n):
        n += 1
        return n * 2

    for i in members:
        n += twice(i) % 3
    return n


def pairwise(items):
    for a, b in zip(items, items[1:]):
        yield a, b


@cases.add
def generator_function(unit, members):
    return sum(FAR[a][b] for a, b in pairwise(members)) + sum(1 for a, b in pairwise(members) if a > b)


@functools.lru_cache(maxsize=None)
def cached(a, b):
    return math.hypot(a - b, PRICE[a] - PRICE[b])


@cases.add
def cached_helper(unit, members):
    return sum(cached(a, b) for a, b in zip(members, members[1:]))


memo = {}


def remembered(a, b):
    if (a, b) not in memo:
        memo[a, b] = math.hypot(a - b, WEIGHT[a] - WEIGHT[b])
    return memo[a, b]


@cases.add
def helper_with_a_memo(unit, members):
    return sum(remembered(a, b) for a, b in zip(members, members[1:]))


class Tariff:
    def __init__(self, base, steps):
        self.base, self.steps = base, steps

    def __call__(self, unit, members):
        load = sum(WEIGHT[i] for i in members)
        return self.base + sum(rate * max(0, load - start) for start, rate in self.steps)

    def of(self, unit, members):
        return self(unit, members) * (unit + 1)


tariff = Tariff(5, [(0, 1), (40, 1.5), (90, 3)])
tariff.__name__ = "object_that_is_called"
cases.add(tariff)
cases.add(Tariff(2, [(10, 0.5)]).of)
cases.add(functools.update_wrapper(functools.partial(lambda rate, unit, members: rate * len(members), 2.5), leg))


# -- itertools, heapq, functools -----------------------------------------------------------------


@cases.add
def parallel_machines(unit, members):
    free = [0, 0, 0]
    end = 0
    for i in members:
        done = heapq.heappop(free) + WEIGHT[i]
        heapq.heappush(free, done)
        end = max(end, done)
    return end


@cases.add
def heap_of_tuples(unit, members):
    heap = []
    for i in members:
        heapq.heappush(heap, (WEIGHT[i] % 5, PRICE[i], i))
    total = 0
    while heap:
        a, b, i = heapq.heappop(heap)
        total = total * 1.01 + a * b + i
    return total


@cases.add
def heap_as_a_list(unit, members):
    heap = [WEIGHT[i] for i in members]
    heapq.heapify(heap)
    if len(heap) > 2:
        heapq.heapreplace(heap, 7)
        heapq.heappushpop(heap, 9)
    return sum(k * x for k, x in enumerate(heap))


@cases.add
def smallest_and_largest(unit, members):
    three = heapq.nsmallest(3, (WEIGHT[i] for i in members))
    return sum(three) - sum(heapq.nlargest(2, members, key=lambda i: PRICE[i]))


@cases.add
def iterators_cut(unit, members):
    return (
        sum(itertools.islice((WEIGHT[i] for i in members), 3))
        - sum(itertools.islice(members, 1, None, 2))
        + 100 * len(list(itertools.takewhile(lambda i: WEIGHT[i] > 6, members)))
        + sum(itertools.starmap(lambda a, b: FAR[a][b], zip(members, members[1:])))
    )


@cases.add
def iterators_joined(unit, members):
    a = [WEIGHT[i] for i in members[:6]]
    return sum(x * y for x in itertools.chain(a, a) for y in itertools.chain((1,), (2, 3), (x,)) if x != y) + sum(
        a * b for a, b in itertools.product(range(3), members)
    )


@cases.add
def accumulated(unit, members):
    return sum(itertools.accumulate(PRICE[i] for i in members)) + max(itertools.accumulate(members, initial=0))


@cases.add
def reduced(unit, members):
    return functools.reduce(lambda a, i: (a * 31 + WEIGHT[i]) % 1009, members, 7) + functools.reduce(
        max, (PRICE[i] for i in members), 0
    )


@cases.add
def operators_as_functions(unit, members):
    return sum(map(operator.mul, [WEIGHT[i] for i in members], members)) + sum(map(WEIGHT.__getitem__, members))


@cases.refused("a deque that changes", at="window, total")
def last_of_a_window(unit, members):
    window, total = deque(maxlen=3), 0
    for i in members:
        window.append(WEIGHT[i])
        total += max(window) - window[0]
    return total


@cases.add
def last_three_by_hand(unit, members):
    window, total = [], 0
    for i in members:
        window.append(WEIGHT[i])
        if len(window) > 3:
            window.pop(0)
        total += max(window)
    return total


@cases.refused("a sum of Fraction", at="return")
def fractions(unit, members):
    return float(sum(Fraction(1, WEIGHT[i]) for i in members[:2])) if len(members) == 1 else 0


# -- other kinds of functions --------------------------------------------------------------------


@cases.add(kind="global", lists=False)
def balance(values):
    counts = [0] * UNITS
    for value in values:
        counts[value] += 1
    return max(counts) - min(counts)


@cases.add(kind="global", lists=False)
def balance_with_a_counter(values):
    count = Counter(values)
    return sum((count[unit] - MEMBERS / UNITS) ** 2 for unit in range(UNITS))


@cases.add(kind="global", lists=False, unassigned=True)
def balance_of_the_assigned(values):
    count = Counter(value for value in values if value is not None)
    return sum(abs(count[unit] - 3) for unit in range(UNITS)) + values.count(None)


@cases.add(kind="global")
def longest_list(lists):
    return max(sum(WEIGHT[i] for i in row) for row in lists)


@cases.add(kind="global")
def variance_of_the_loads(lists):
    loads = [sum(WEIGHT[i] for i in row) for row in lists]
    mean = sum(loads) / len(loads)
    return sum((load - mean) ** 2 for load in loads) / len(loads)


@cases.add(kind="global")
def neighbouring_lists(lists):
    empty = lists.count([]) + (lists.index([]) if [] in lists else 0)
    return sum(1 for a, b in zip(lists, lists[1:]) if a and b and a[-1] < b[0]) + 10 * empty


@cases.add(kind="distance")
def straight_line(a, b):
    return math.dist(PLACE[a], PLACE[b]) + 0.25 * (GROUP[a] != GROUP[b])


DEMANDS = tuple({"factor": rng.uniform(0.5, 2), "late": rng.sample(range(MEMBERS), 5)} for _ in range(6))


@cases.add(scenarios=DEMANDS)
def load_in_a_scenario(unit, members, scenario):
    return scenario["factor"] * sum(WEIGHT[i] for i in members) + sum(i in scenario["late"] for i in members)


@cases.add(kind="global", scenarios=DEMANDS)
def longest_in_a_scenario(lists, scenario):
    return max(len(row) for row in lists) * scenario["factor"]


@cases.add
def positional_and_keyword_only(unit, members, /, factor=2, *, bonus=3):
    return factor * len(members) - bonus


numbers = [f"n{k}" for k in range(5)]
collections_of = {name: k for k, name in enumerate(numbers)}


@cases.add
def looked_up_by_a_made_name(unit, members):
    return sum(collections_of.get(f"n{GROUP[i] + unit}", -1) for i in members) + collections.OrderedDict(a=2)["a"]
