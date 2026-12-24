"""Functions that do more than answer, or answer differently each time: they stay in Python, unless it shows nowhere."""

import collections
import datetime
import random
import time

from . import MEMBERS, UNITS, Cases

cases = Cases(__name__)
rng = random.Random(3)
WEIGHT = [rng.randint(1, 30) for _ in range(MEMBERS)]
GROUP = [rng.randrange(4) for _ in range(MEMBERS)]

asked, times, table = [], {}, [0] * UNITS
number = 0
numbers = iter(range(10**9))


@cases.refused("it changes `asked`, which is not its own", at="asked.append")
def appends_outside(unit, members):
    asked.append(unit)
    return len(members)


@cases.refused("`times`", at="times[unit]")
def counts_outside(unit, members):
    times[unit] = times.get(unit, 0) + 1
    return len(members)


def count_of(unit):
    times[unit] = times.get(unit, 0) + 1
    return times[unit]


@cases.refused("`times`", at="return count_of")
def helper_that_counts(unit, members):
    return count_of(unit) + len(members)


def next_number():
    global number
    number += 1
    return number


@cases.refused("`next_number` changes `number`", at="return next_number")
def helper_with_a_global(unit, members):
    return next_number() + len(members)


class Log:
    def __init__(self):
        self.count = 0

    def note(self):
        self.count += 1
        return self.count


log = Log()


@cases.refused("`note` changes `self.count`", at="return log.note")
def method_with_state(unit, members):
    return log.note() + len(members)


@cases.refused("`random` answers differently every time", at="return random")
def draws(unit, members):
    return random.random() + len(members)


def noisy(x):
    return x + random.gauss(0, 1)


@cases.refused("`noisy` calls `random.gauss`, which answers differently", at="return")
def helper_that_draws(unit, members):
    return noisy(unit) + len(members)


@cases.refused("`time` answers differently every time", at="return (time")
def reads_the_clock(unit, members):
    return (time.time() % 7) + len(members)


@cases.refused("`now` answers differently every time", at="return datetime")
def reads_the_date(unit, members):
    return datetime.datetime.now().microsecond + len(members)


@cases.refused("an iterator of the caller's is used up", at="return next")
def uses_an_iterator_up(unit, members):
    return next(numbers) + len(members)


@cases.refused("`acc`", at="acc.append")
def changes_its_default(unit, members, acc=[]):  # noqa: B006
    acc.append(1)
    return len(members)


# -- what is changed is the function's own -------------------------------------------------------


@cases.add
def changes_the_members_it_was_given(unit, members):
    members.append(3)
    members.sort()
    return members[0] + len(members)


def add_load(loads, i):
    loads[GROUP[i]] += WEIGHT[i]


@cases.refused("`add_load` changes `loads`", at="add_load(loads")
def helper_that_changes_a_list_it_is_given(unit, members):
    loads = [0] * 4
    for i in members:
        add_load(loads, i)
    return max(loads)


def tally(counts, members):
    for i in members:
        counts[GROUP[i]] += 1
    return counts


@cases.add
def helper_that_fills_a_new_list(unit, members):
    return max(tally([0] * 4, members))


def bump(counts, k):
    counts[k % 4] += 1
    return counts[k % 4]


@cases.add
def list_that_is_new_for_every_call(unit, members):
    return bump([0] * 4, unit) + bump([0] * 4, unit) + len(members)


@cases.refused("`second` is changed by a function inside", at="def add")
def function_inside_that_changes_a_list(unit, members):
    first = [WEIGHT[i] for i in members]
    second = first

    def add():
        second.append(1)

    add()
    return len(first)


@cases.refused("`nonlocal`", at="nonlocal total")
def function_inside_that_assigns(unit, members):
    total = 0

    def add(i):
        nonlocal total
        total += WEIGHT[i]

    for i in members:
        add(i)
    return total


# -- statements that have no translation ---------------------------------------------------------


@cases.refused("`try`", at="try:")
def handles_an_exception(unit, members):
    try:
        return {0: 1, 1: 2}[unit] + len(members)
    except KeyError:
        return 0


@cases.refused("`match`", at="match unit")
def matches(unit, members):
    match unit:
        case 0:
            return len(members)
    return 0


@cases.refused("not a number", at="return [")
def returns_a_list(unit, members):
    return [len(members)]


@cases.add
def prints_what_never_happens(unit, members):
    limits = collections.OrderedDict(a=100)
    if unit > limits["a"]:
        raise RuntimeError(f"unit {unit}")
    return len(members)
