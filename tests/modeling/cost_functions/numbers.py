"""Python's numbers: ints without a largest one, exact comparisons, rounding, and what raises."""

import math
import random
import sys

from . import MEMBERS, UNITS, Cases

cases = Cases(__name__)
#: Before Python 3.14 `sum` adds an int among floats in another way than a float. A copy does too where it can tell
#: them apart, which a variable that is one or the other does not say: its last digit can differ.
OLDER = sys.version_info < (3, 14)
rng = random.Random(5)
WEIGHT = [rng.randint(1, 30) for _ in range(MEMBERS)]
PRICE = [rng.uniform(0, 9) for _ in range(MEMBERS)]
WIDE = [rng.uniform(-1, 1) * 10.0 ** rng.randint(-18, 18) for _ in range(MEMBERS)]
CLOCK = [2**53 + 1 + 2 * i for i in range(MEMBERS)]
LARGE = [4 * 10**18 + i for i in range(MEMBERS)]
MIXED = [w if k % 2 else p for k, (w, p) in enumerate(zip(WEIGHT, PRICE))]


@cases.add
def division_and_remainder(unit, members):
    x, y = sum(WEIGHT[i] - 15 for i in members), sum(PRICE[i] - 4.5 for i in members)
    return x // 7 + x % 7 + (-x) // 4 + (x % -5) + y // 1.5 + y % 1.5 + (-y) // 0.7 + y % -0.7


@cases.add
def division_by_zero(unit, members):
    return 10 // (len(members) - 2) + 7 % (len(members) - 1) + 1 / (unit - 2)


@cases.add
def rounding(unit, members):
    half = len(members) / 2
    return round(half) + round(-half + 0.25) + int(-1.5 * len(members)) + math.floor(-half) + math.ceil(-half)


@cases.add
def rounded_to_digits(unit, members):
    return round(sum(PRICE[i] for i in members), 2)


@cases.add
def powers(unit, members):
    return sum(PRICE[i] ** 2 + PRICE[i] ** 3 + PRICE[i] ** 0.5 + 2 ** (WEIGHT[i] % 5) for i in members)


@cases.add
def negative_root(unit, members):
    """A complex number in Python, which has no order."""
    return max(0.0, (sum(WEIGHT[i] for i in members) - 100.5) ** 0.5)


@cases.add
def exponential_past_the_largest(unit, members):
    return min(1000.0, math.exp(sum(WEIGHT[i] for i in members) * 5))


@cases.add
def outside_the_domain(unit, members):
    return max(0.0, math.acos(1.0 + 1e-12 * len(members)))


@cases.add
def int_of_infinity(unit, members):
    return int(math.inf if not members else 1.0) % 7


@cases.add(asks=True)
def int_past_64_bits(unit, members):
    return sum(LARGE[i] for i in members) % 1000


@cases.add(asks=True)
def int_of_a_large_float(unit, members):
    return int(1e18 * len(members)) / 1e18


@cases.add(asks=True)
def int_and_float_past_53_bits(unit, members):
    return sum(1 for i in members if CLOCK[i] > float(2**53 + 2 * i))


@cases.add(asks=True)
def quotient_past_53_bits(unit, members):
    return sum(CLOCK[i] * 3 / 7 for i in members[:2]) % 1.0e6


@cases.add
def sum_of_floats(unit, members):
    """Which Python compensates since 3.12."""
    return sum(PRICE[i] for i in members) + sum([WIDE[i] for i in members])


@cases.add(close=OLDER)
def sum_of_ints_and_floats(unit, members):
    return sum(MIXED[i] for i in members) + sum(x for i in members for x in (PRICE[i], WEIGHT[i], 0.1))


@cases.add(close=OLDER)
def sum_of_ints_among_wide_floats(unit, members):
    """Python 3.14 compensates for them too, 3.12 does not."""
    return sum(x for i in members for x in (WIDE[i], WEIGHT[i], 0.1)) + sum([WIDE[i] if i % 3 else i for i in members])


@cases.add
def exact_sum(unit, members):
    return math.fsum(WIDE[i] for i in members)


@cases.add
def added_one_by_one(unit, members):
    total = 0.1
    for i in members:
        total += WIDE[i]
        total -= PRICE[i] * 3
    return total


@cases.add
def bools_as_numbers(unit, members):
    many = len(members) > 4
    return many + many + (True if unit else False) * 3 + (not many) - (many & (unit == 1)) + sum([many, 2, many])


@cases.add
def bits(unit, members):
    mask = 0
    for i in members:
        mask |= 1 << i
    return (mask & 0b1011) + (mask | 5) + (mask ^ 5)


@cases.add
def functions_of_math(unit, members):
    load = sum(PRICE[i] for i in members)
    return math.sqrt(load) + math.log1p(load) + math.hypot(load, 3) + math.gcd(len(members), 6) + math.comb(5, unit)


@cases.add
def minimum_of_none(unit, members):
    return min(WEIGHT[i] for i in members)


@cases.add
def index_past_the_end(unit, members):
    return WEIGHT[len(members) * 3] + members[1]


@cases.add
def key_that_is_not_there(unit, members):
    return {k: k * k for k in range(0, UNITS, 2)}[unit]
