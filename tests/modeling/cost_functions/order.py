"""What is read before it changes, changed while it is gone through, or known under two names."""

import itertools
import random

from . import MEMBERS, Cases

cases = Cases(__name__)
rng = random.Random(3)
WEIGHT = [rng.randint(1, 30) for _ in range(MEMBERS)]
GROUP = [rng.randrange(4) for _ in range(MEMBERS)]
FAR = [[abs(a - b) * 2 + (a * b) % 3 for b in range(MEMBERS)] for a in range(MEMBERS)]


@cases.add
def assigned_after_it_is_read(unit, members):
    before = total = 0
    for i in members:
        total += before * 100 + (before := WEIGHT[i])
    return total


@cases.add
def assigned_in_a_comparison(unit, members):
    last, n = 5, 0
    for i in members:
        if last < (last := WEIGHT[i]):
            n += 1
    return n


@cases.add
def assigned_among_arguments(unit, members):
    last, n = 5, 0
    for i in members:
        n += max(last, (last := WEIGHT[i]), last - 1)
    return n


@cases.add
def assigned_in_an_index(unit, members):
    at = total = 0
    for i in members:
        total += FAR[at][(at := i)]
    return total


@cases.add
def assigned_behind_an_and(unit, members):
    x, total = 1, 0
    for i in members:
        if WEIGHT[i] > 10 and (x := WEIGHT[i]) > 15:
            total += x
        else:
            total += 100 * x
    return total


@cases.add
def assigned_in_a_list(unit, members):
    x = 1
    row = [x, (x := unit + 2), x]
    return row[0] * 100 + row[1] * 10 + row[2] + len(members)


@cases.add
def popped_between_two_reads(unit, members):
    row = [WEIGHT[i] for i in members] + [1, 2]
    return len(row) * 1000 + row.pop() + len(row)


@cases.add
def swapped(unit, members):
    a, b = 1, 2
    for i in members:
        a, b = b, a + WEIGHT[i]
    row = [WEIGHT[i] for i in members] + [3, 4]
    row[0], row[-1] = row[-1], row[0]
    return a * 7 + b + row[0] * 100 + row[-1]


@cases.add
def list_that_grows_in_its_loop(unit, members):
    row = [WEIGHT[i] for i in members]
    total = 0
    for x in row:
        total += x
        if x > 20 and len(row) < 60:
            row.append(x - 10)
    return total


@cases.add
def dict_that_grows_in_its_loop(unit, members):
    groups = {GROUP[i]: 1 for i in members}
    for k in groups:
        if k == 1:
            groups[k + 10] = 1  # Python raises
    return len(groups)


@cases.add
def set_that_shrinks_in_its_loop(unit, members):
    groups = {GROUP[i] for i in members}
    for k in range(3):
        for x in groups:
            if x == k:
                groups.discard(x)
                break
    return len(groups)


@cases.add
def list_replaced_in_its_loop(unit, members):
    row, n = [1, 2, 3], 0
    for x in row:
        row = [x, x]
        n += len(row) + x
    return n + sum(row) + len(members)


@cases.add
def values_changed_in_a_loop_over_the_items(unit, members):
    load = {GROUP[i]: WEIGHT[i] for i in members}
    for k, v in load.items():
        load[k] = v + 1
    return sum(load.values())


@cases.add
def iterator_read_later(unit, members):
    stops = [0]
    stops.extend(members)
    stops.append(0)
    legs = zip(stops, stops[1:])
    return sum(FAR[a][b] for a, b in legs)


@cases.add
def function_that_reads_a_later_value(unit, members):
    factor = 1

    def price(i):
        return WEIGHT[i] * factor

    factor = 3
    return sum(price(i) for i in members)


@cases.add
def functions_that_call_each_other(unit, members):
    x = 1

    def one(v):
        y = v + x
        return y

    def two(v):
        y = one(v) + x
        return y * 2

    for i in members:
        x = (two(i) + one(x)) % 11
    return x


@cases.add
def generator_that_reads_a_later_value(unit, members):
    n = 2

    def growing(k):
        z = k
        for i in members:
            z += n
            yield z + WEIGHT[i]

    total = 0
    for k in range(3):
        n += 1
        total += sum(growing(k))
    return total


@cases.add
def name_of_a_comprehension_stays_inside(unit, members):
    i = 7
    total = sum(WEIGHT[i] for i in members)
    return total + i


@cases.add
def never_assigned_without_members(unit, members):
    for i in members:
        last = WEIGHT[i]
    return last


@cases.refused("`del` of a name", at="del x")
def deleted(unit, members):
    x = len(members)
    if x > 3:
        del x
    return x


@cases.add
def unused_value_that_raises(unit, members):
    ratio = 1 / len(members)  # noqa: F841
    return 3


@cases.add
def groups_in_the_order_they_came(unit, members):
    met = {}
    for i in members:
        met.setdefault(GROUP[i], len(met))
    return sum(k * v for k, v in met.items()) + sum(k * (a + 2 * b) for k, (a, b) in enumerate(itertools.pairwise(met)))


@cases.add
def set_in_the_order_of_its_table(unit, members):
    total = 0
    for k, x in enumerate({WEIGHT[i] * 7 for i in members}):
        total += k * x
    return total


# -- a default is worked out, wanted or not: it raises where it does in Python -------------------


@cases.add
def default_of_setdefault(unit, members):
    load = {GROUP[i]: 1 for i in members}
    load.setdefault(0, WEIGHT[len(members) * 3])
    return sum(load.values())


@cases.add
def default_of_get(unit, members):
    load = {GROUP[i]: 1 for i in members}
    return load.get(0, WEIGHT[len(members) * 3])


@cases.add
def default_of_pop(unit, members):
    load = {GROUP[i]: 1 for i in members}
    return load.pop(0, 6 // (len(members) - 2)) + len(load)


@cases.add
def default_of_max(unit, members):
    return max((WEIGHT[i] for i in members), default=WEIGHT[len(members) * 3])


@cases.add
def default_of_next(unit, members):
    return next((i for i in members if WEIGHT[i] > 9), 6 // (len(members) - 2))


BONUS = {(0, unit): 5 for unit in range(3)}


@cases.add
def default_of_get_from_data(unit, members):
    total = 0
    for i in members:
        total += WEIGHT[i]
    return BONUS.get((0, unit), unit % total)


@cases.add
def looked_for_in_an_empty_set(unit, members):
    total = 0
    for i in members:
        total += WEIGHT[i]
    return 1 if unit % total in set() else 2


PARTNER = [None if i % 3 else i for i in range(MEMBERS)]


@cases.refused("as a key", at="{steps, PARTNER[i]}")
def none_among_counts_as_keys(unit, members):
    steps = total = 0
    for i in members:
        steps += WEIGHT[i]
        total += len({steps, PARTNER[i]})
    return total
