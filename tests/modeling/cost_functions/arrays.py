"""numpy's arrays in cost functions: read at the members, reduced along an axis, filled in a loop."""

import math
import random

import numpy as np

from . import MEMBERS, UNITS, Cases

cases = Cases(__name__)
draw = random.Random(5)
N, U = MEMBERS, UNITS
rng = np.random.default_rng(3)
D = rng.uniform(0, 50, (N, N)).round(1)
D = (D + D.T) / 2
np.fill_diagonal(D, 0.0)
W = rng.integers(1, 12, N)
F = rng.uniform(-3, 9, N).round(2)
B = rng.random(N) < 0.4
P = rng.uniform(-5, 5, (N, 2))
C = rng.uniform(0, 9, (U, N))
SK = rng.random((U, N)) < 0.6
VEC = rng.uniform(0, 5, (N, 3)).round(1)
CAP = np.array([20.0, 22.5, 30.0])
CAPU = rng.integers(20, 60, U)
G = rng.integers(0, 4, N)
READY = rng.integers(0, 40, N)
DUE = READY + rng.integers(5, 60, N)
SERV = rng.uniform(1, 4, N)
RAG = [rng.uniform(0, 3, draw.randint(0, 5)) for _ in range(N)]
AVAIL = [rng.random(8) < 0.7 for _ in range(N)]
NAMES = np.array([draw.choice(["a", "bb", "c"]) for _ in range(N)])
F32 = F.astype("float32")
I32 = W.astype("int32")


@cases.add
def take_sum(unit, members):
    return W[members].sum()


@cases.add
def take_float_sum(unit, members):
    return F[members].sum()


@cases.add
def np_sum_take(unit, members):
    return np.sum(F[members])


@cases.add
def capacity(unit, members):
    return max(0, W[members].sum() - CAPU[unit])


@cases.add
def capacity_np(unit, members):
    return np.maximum(0, W[members].sum() - CAPU[unit])


@cases.add
def vec_capacity(unit, members):
    return np.maximum(0, VEC[members].sum(axis=0) - CAP).sum()


@cases.add
def vec_capacity_np(unit, members):
    return float(np.sum(np.clip(np.sum(VEC[members], axis=0) - CAP, 0, None)))


@cases.add
def loop_vec(unit, members):
    load = np.zeros(3)
    for i in members:
        load += VEC[i]
    return np.maximum(load - CAP, 0).sum()


@cases.add
def loop_vec2(unit, members):
    load = np.zeros(3)
    for i in members:
        load = load + VEC[i]
    return (np.maximum(load - CAP, 0) ** 2).sum()


@cases.add
def loop_vec_sum(unit, members):
    if not members:
        return 0
    return np.maximum(sum((VEC[i] for i in members)) - CAP, 0).sum()


@cases.add
def route_fancy(unit, members):
    return D[members[:-1], members[1:]].sum()


@cases.add
def route_arr(unit, members):
    if not members:
        return 0.0
    r = np.array(members)
    return D[r[:-1], r[1:]].sum() + D[0, r[0]] + D[r[-1], 0]


@cases.add
def route_concat(unit, members):
    r = np.concatenate(([0], members, [0]))
    return D[r[:-1], r[1:]].sum()


@cases.add
def route_r(unit, members):
    r = np.r_[0, members, 0]
    return D[r[:-1], r[1:]].sum()


@cases.add
def route_list(unit, members):
    r = [0] + list(members) + [0]
    return D[r[:-1], r[1:]].sum()


@cases.add
def route_loop(unit, members):
    total = 0.0
    prev = 0
    for i in members:
        total += D[prev, i]
        prev = i
    return total + D[prev, 0]


@cases.add
def route_loop2(unit, members):
    total = 0.0
    prev = 0
    for i in members:
        total += D[prev][i]
        prev = i
    return total + D[prev][0]


@cases.add
def euclid(unit, members):
    if len(members) < 2:
        return 0
    p = P[members]
    return np.sqrt(((p[1:] - p[:-1]) ** 2).sum(axis=1)).sum()


@cases.add
def euclid_diff(unit, members):
    return np.linalg.norm(np.diff(P[members], axis=0), axis=1).sum()


@cases.add(close=True)
def euclid_loop(unit, members):
    return sum((np.linalg.norm(P[a] - P[b]) for a, b in zip(members, members[1:])))


@cases.add
def euclid_dist(unit, members):
    return sum((math.dist(P[a], P[b]) for a, b in zip(members, members[1:])))


@cases.add
def euclid_hypot(unit, members):
    return sum((np.hypot(P[a][0] - P[b][0], P[a, 1] - P[b, 1]) for a, b in zip(members, members[1:])))


@cases.add
def centroid(unit, members):
    if not members:
        return 0
    p = P[members]
    c = p.mean(axis=0)
    return ((p - c) ** 2).sum()


@cases.add
def pairwise(unit, members):
    return D[np.ix_(members, members)].sum() / 2


@cases.add
def pairwise_triu(unit, members):
    return np.triu(D[np.ix_(members, members)], 1).sum()


@cases.add
def pairwise_loop(unit, members):
    return sum((D[a, b] for i, a in enumerate(members) for b in members[i + 1 :]))


@cases.add
def pay(unit, members):
    return C[unit, members].sum()


@cases.add
def pay2(unit, members):
    return C[unit][members].sum()


@cases.add
def pay_mean(unit, members):
    return C[unit, members].mean() if members else 0


@cases.add
def skills(unit, members):
    return np.count_nonzero(~SK[unit, members])


@cases.add
def skills2(unit, members):
    return (~SK[unit, members]).sum()


@cases.add
def skills3(unit, members):
    return len(members) - SK[unit, members].sum()


@cases.add
def skills_all(unit, members):
    return 0 if SK[unit, members].all() else 10


@cases.add
def skills_any(unit, members):
    return 5 if (~SK[unit][members]).any() else 0


@cases.add
def mask_sum(unit, members):
    a = np.array(members, dtype=int)
    return F[a[B[a]]].sum()


@cases.add
def mask_where(unit, members):
    return np.where(B[members], F[members], 0).sum()


@cases.add
def bincount(unit, members):
    return (np.bincount(G[members], minlength=4) ** 2).sum()


@cases.add
def bincount_max(unit, members):
    return np.bincount(G[members], minlength=4).max()


@cases.add
def bincount_w(unit, members):
    return np.bincount(G[members], weights=F[members], minlength=4).max()


@cases.add
def bincount_direct(unit, members):
    c = np.bincount([G[i] for i in members], minlength=4)
    return c.max() - c.min()


@cases.add
def spread(unit, members):
    return W[members].max() - W[members].min() if members else 0


@cases.add
def spread_ptp(unit, members):
    return np.ptp(W[members]) if members else 0


@cases.add
def std(unit, members):
    return np.std(W[members]) if members else 0


@cases.add
def var(unit, members):
    return W[members].var(ddof=1) if len(members) > 1 else 0


@cases.add
def median(unit, members):
    return np.median(F[members]) if members else 0


@cases.add
def uniq(unit, members):
    return len(np.unique(G[members]))


@cases.add
def uniq_counts(unit, members):
    _, c = np.unique(G[members], return_counts=True)
    return (c * (c - 1) // 2).sum()


@cases.add
def dup(unit, members):
    return len(members) - np.unique(G[members]).size


@cases.add
def lateness(unit, members):
    t = np.cumsum(SERV[members])
    return np.maximum(0, t - DUE[members]).sum()


@cases.add
def windows(unit, members):
    t = 0.0
    late = 0.0
    prev = 0
    for i in members:
        t = max(t + D[prev, i], READY[i]) + SERV[i]
        late += max(0.0, t - DUE[i])
        prev = i
    return late


@cases.add
def load_arr(unit, members):
    load = np.zeros(4)
    for i in members:
        load[G[i]] += F[i]
    return load.max() - load.min()


@cases.add
def load_int(unit, members):
    load = np.zeros(4, dtype=int)
    for i in members:
        load[G[i]] += 1
    return int((load * load).sum())


@cases.add
def add_at(unit, members):
    load = np.zeros(4)
    np.add.at(load, G[members], F[members])
    return np.abs(load).sum()


@cases.add
def slots(unit, members):
    busy = np.zeros(40, dtype=int)
    for i in members:
        busy[READY[i] : READY[i] + 5] += 1
    return np.maximum(busy - 1, 0).sum()


@cases.add
def slots2(unit, members):
    busy = np.zeros(120)
    for i in members:
        busy[READY[i] : DUE[i]] += F[i]
    return busy.max()


@cases.add
def grid(unit, members):
    g = np.zeros((4, 3))
    for i in members:
        g[G[i]] += VEC[i]
    return g.max(axis=0).sum()


@cases.add
def grid2(unit, members):
    g = np.zeros((4, 3))
    for i in members:
        g[G[i], i % 3] += 1
    return (g > 1).sum()


@cases.add
def gaps(unit, members):
    s = np.sort(READY[members])
    return np.sum(np.diff(s) > 5)


@cases.add
def gaps2(unit, members):
    s = np.sort(READY[members])
    g = np.diff(s)
    return g[g > 5].sum()


@cases.add
def gaps3(unit, members):
    s = np.sort(READY[members])
    g = np.diff(s)
    return np.maximum(g - 5, 0).sum()


@cases.add(asks=True)
def argsorted(unit, members):
    if not members:
        return 0
    a = np.array(members)
    o = np.argsort(F[a])
    return D[a[o][:-1], a[o][1:]].sum()


@cases.add
def argmax(unit, members):
    return members[np.argmax(F[members])] if members else 0


@cases.add
def argmin(unit, members):
    return F[members].argmin() if members else 0


@cases.add(close=True)
def dot(unit, members):
    return np.dot(W[members], F[members])


@cases.add(close=True)
def dot2(unit, members):
    return W[members] @ F[members]


@cases.add(close=True)
def dot_mat(unit, members):
    x = np.zeros(N)
    x[members] = 1
    return x @ D @ x


@cases.add
def onehot(unit, members):
    x = np.zeros(N, dtype=bool)
    x[members] = True
    return F[~x].sum()


@cases.add(close=True)
def quad(unit, members):
    v = VEC[members].sum(axis=0)
    return v @ v


@cases.add
def outer(unit, members):
    return np.outer(W[members], W[members]).sum() if members else 0


@cases.add
def absdiff(unit, members):
    return np.abs(np.subtract.outer(READY[members], READY[members])).sum() / 2


@cases.add
def broadcast(unit, members):
    r = READY[members]
    return (np.abs(r[:, None] - r[None, :]) < 5).sum() - len(members)


@cases.add
def isin(unit, members):
    return np.isin(members, [1, 5, 7]).sum()


@cases.add
def logic(unit, members):
    return np.logical_and(B[members], F[members] > 0).sum()


@cases.add
def logic2(unit, members):
    return (B[members] & (F[members] > 0) | (W[members] == 3)).sum()


@cases.add(close=True)
def expo(unit, members):
    return np.exp(-F[members] / 5).sum()


@cases.add(close=True)
def logs(unit, members):
    return np.log1p(W[members]).sum()


@cases.add
def rounding(unit, members):
    return np.round(F[members], 1).sum()


@cases.add
def ceil(unit, members):
    return np.ceil(W[members].sum() / 10)


@cases.add
def floors(unit, members):
    return np.floor(F[members]).sum()


@cases.add
def names(unit, members):
    return sum((NAMES[i] == "a" for i in members))


@cases.refused("type <U2", at="return")
def names2(unit, members):
    return (NAMES[members] == "a").sum()


@cases.refused("type float32", at="return")
def f32(unit, members):
    return float(F32[members].sum())


@cases.add
def f32i(unit, members):
    return sum((float(F32[i]) for i in members))


@cases.refused("type int32", at="return")
def i32(unit, members):
    return I32[members].sum()


@cases.add
def ragged(unit, members):
    return sum((RAG[i].sum() for i in members))


@cases.add
def ragged2(unit, members):
    return max((len(RAG[i]) for i in members), default=0)


@cases.add
def avail(unit, members):
    return sum((not AVAIL[i][unit] for i in members))


@cases.add
def avail2(unit, members):
    if not members:
        return 0
    a = np.ones(8, dtype=bool)
    for i in members:
        a &= AVAIL[i]
    return 0 if a.any() else 100


@cases.add
def avail3(unit, members):
    a = np.zeros(8, dtype=int)
    for i in members:
        a += AVAIL[i]
    return a.min()


@cases.add(asks=True)
def matrix(unit, members):
    x = np.array([[W[i], F[i]] for i in members])
    return x.sum() if members else 0


@cases.add
def tolist(unit, members):
    return sum(W[members].tolist())


@cases.add
def enumerated(unit, members):
    return sum((i * w for i, w in enumerate(W[members])))


@cases.add
def zipped(unit, members):
    return sum((a * b for a, b in zip(W[members], F[members])))


@cases.add
def empties(unit, members):
    return np.array([F[i] for i in members]).sum()


@cases.add
def arange(unit, members):
    return (np.arange(len(members)) * F[members]).sum()


@cases.add
def cumulative(unit, members):
    return np.cumsum(W[members]).max() if members else 0


@cases.add
def maxacc(unit, members):
    return np.maximum.accumulate(F[members]).sum() if members else 0


@cases.add
def neg(unit, members):
    return (-F[members]).sum()


@cases.add
def intdiv(unit, members):
    return (W[members] // 4).sum() + (W[members] % 4).max(initial=0) if False else (W[members] // 4).sum()


@cases.add
def mod(unit, members):
    return (READY[members] % 7 == 0).sum()


@cases.add
def weekend(unit, members):
    return np.isin(READY[members] % 7, (5, 6)).sum()


@cases.add
def sqrt_scalar(unit, members):
    return np.sqrt(len(members))


@cases.add
def scalar_abs(unit, members):
    return np.abs(len(members) - 4)


@cases.add
def scalar_max(unit, members):
    return np.max([0, len(members) - 4])


@cases.add
def scalar_sum(unit, members):
    return np.sum([F[i] for i in members])


@cases.add
def mean_abs(unit, members):
    return np.abs(F[members] - F[members].mean()).sum() if members else 0


@cases.add
def lists_of(unit, members):
    return np.array(members).sum()


@cases.add
def consecutive(unit, members):
    a = np.zeros(N, dtype=int)
    a[members] = 1
    run = best = 0
    for x in a:
        run = run + 1 if x else 0
        best = max(best, run)
    return best


@cases.add
def conv(unit, members):
    a = np.zeros(N + 1, dtype=int)
    a[members] = 1
    return (a[1:] & a[:-1]).sum()


@cases.add
def edges(unit, members):
    a = np.zeros(N + 2, dtype=int)
    a[np.array(members, dtype=int) + 1] = 1
    return np.abs(np.diff(a)).sum()


@cases.add
def where1(unit, members):
    return len(np.where(F[members] > 2)[0])


@cases.add
def nonzero(unit, members):
    return np.flatnonzero(B[members]).sum()


@cases.add
def size(unit, members):
    return W[members].size + F.size + P[members].shape[0] + P.shape[1]


@cases.add
def transposed(unit, members):
    return P[members].T[0].sum()


@cases.add
def column(unit, members):
    return P[members, 0].sum() - P[members][:, 1].sum()


@cases.add
def last_col(unit, members):
    return VEC[members][:, -1].max() if members else 0


@cases.add
def rev(unit, members):
    return F[members][::-1].cumsum().sum()


@cases.add
def copy_change(unit, members):
    a = F.copy()
    a[members] = 0
    return a.sum()


@cases.add
def cap_left(unit, members):
    left = CAP.copy()
    for i in members:
        left -= VEC[i]
    return -left.min()


@cases.add(close=True)
def norm_all(unit, members):
    return np.linalg.norm(VEC[members].sum(axis=0) - CAP)


@cases.add
def all_close(unit, members):
    return np.sum((W[members] >= 3) * F[members])


@cases.add
def where_scalar(unit, members):
    return np.where(len(members) > 3, 5, 0).item() if False else 5 if len(members) > 3 else 0


@cases.add
def minmax(unit, members):
    return np.minimum(F[members], 4).sum() + np.minimum(W[members].sum(), 30)


@cases.add
def prod(unit, members):
    return np.prod(1 - 0.01 * F[members])


@cases.add
def fmean(unit, members):
    return np.average(F[members]) if members else 0


@cases.refused("`percentile` of numpy", at="return")
def percent(unit, members):
    return np.percentile(F[members], 75) if members else 0


@cases.refused("`einsum` of numpy", at="return")
def einsum(unit, members):
    return np.einsum("ij->", VEC[members])


@cases.add
def star(unit, members):
    return max(F[members], default=0)


@cases.refused("a view of `a`")
def view_changed(unit, members):
    a = np.zeros(5)
    b = a[1:3]
    for i in members:
        a[i % 5] += 1
    return b.sum()


@cases.refused("something else holds it", at="a[i")
def alias(unit, members):
    a = np.zeros(5)
    b = a
    for i in members:
        a[i % 5] += 1
    return b.sum()


@cases.refused("changes `row`", at="row =")
def row_view(unit, members):
    a = np.zeros((3, 4))
    for i in members:
        row = a[i % 3]
        row[G[i]] += 1
    return (a > 1).sum()


@cases.add
def dup_index(unit, members):
    a = np.zeros(4)
    a[G[members]] += 1
    return a.sum()


@cases.add
def overlap(unit, members):
    a = F[members].copy()
    a[1:] += a[:-1]
    return a.sum()


@cases.add
def overlap2(unit, members):
    a = F[members].copy()
    a += a[::-1]
    return (a * np.arange(len(members))).sum()


@cases.refused("floats in an array of ints", at="a[i")
def int_float(unit, members):
    a = np.zeros(3, dtype=int)
    for i in members:
        a[i % 3] = F[i]
    return a.sum()


@cases.add
def by_group(unit, members):
    a = np.array(members, dtype=int)
    g = G[a]
    return sum((F[a[g == k]].sum() ** 2 for k in range(4)))


@cases.add
def zero_div(unit, members):
    return (F[members] / (W[members] - 3)).sum() if len(members) < 3 else 0


def helper_arr(x):
    return np.abs(x - x.mean()).max()


@cases.add
def helper(unit, members):
    return helper_arr(F[members]) if members else 0


@cases.add
def list_index(unit, members):
    return F[list(members)].sum() + F[sorted(members)][:1].sum()


@cases.refused("in one place and", at="return")
def tuple_index(unit, members):
    return VEC[tuple(members[:2])] if len(members) == 2 and members[1] < 3 else 0


@cases.refused("`.reshape()`", at="return")
def reshape(unit, members):
    return VEC[members].reshape(-1).sum()


@cases.add
def ravel(unit, members):
    return VEC[members].ravel()[::2].sum()


@cases.add
def stack(unit, members):
    return np.vstack([VEC[i] for i in members]).max() if members else 0


@cases.add
def big_int(unit, members):
    return (W[members].astype(np.int64) ** 3).sum()


@cases.add
def dtype_float(unit, members):
    return np.array(members, dtype=float).sum() / 2


@cases.add
def full(unit, members):
    return np.full(3, len(members)).sum() + np.ones(2).sum()


@cases.add
def neg_index(unit, members):
    return F[-1] + F[-len(members) - 1] if len(members) < N else 0


@cases.add
def any_mat(unit, members):
    return (SK[:, members].sum(axis=0) < 3).sum()


@cases.add
def argwhere_col(unit, members):
    return SK[:, members].any(axis=1).sum()


@cases.add(kind="global")
def g_balance(s):
    a = np.array([W[r].sum() for r in s])
    return a.max() - a.min()


@cases.add(kind="global")
def g_count(s):
    return np.std([len(r) for r in s])


@cases.add(kind="global")
def g_sizes(s):
    return np.bincount([len(r) for r in s]).max()


@cases.add(kind="global", lists=False)
def v_count(s):
    return np.bincount(s, minlength=U).max()


@cases.add(kind="global", lists=False)
def v_arr(s):
    a = np.array(s)
    return (a[1:] == a[:-1]).sum()


@cases.add(kind="global", lists=False)
def v_cost(s):
    return C[s, np.arange(N)].sum()


@cases.add(kind="global", lists=False)
def v_group(s):
    a = np.asarray(s)
    return sum((np.maximum(W[a == u].sum() - CAPU[u], 0) for u in range(U)))


@cases.add
def not_of_a_bool(unit, members):
    """Which is numpy's own: ~True of Python is -2."""
    return sum(~SK[unit, i] for i in members)


@cases.add
def types_of_an_element(unit, members):
    return sum(isinstance(W[i], np.integer) + 2 * isinstance(W[i], int) + 4 * (SK[unit, i] is True) for i in members)


# -- the rest of the library ------------------------------------------------------------------------------------------


@cases.add
def zeros_like(unit, members):
    load = np.zeros_like(W)
    for i in members:
        load[G[i]] += W[i]
    return load.max()


@cases.add
def ones_like(unit, members):
    seen = np.ones_like(F)
    for i in members:
        seen[i] = F[i]
    return seen.sum()


@cases.add
def ranks(unit, members):
    return (np.arange(len(members)) * W[members]).sum() + np.arange(2, 20, 3).sum()


@cases.add
def full_of(unit, members):
    best = np.full(4, 100)
    for i in members:
        best[G[i]] = min(best[G[i]], W[i])
    return best.sum()


@cases.add
def nonzero_again(unit, members):
    return np.nonzero(B[members])[0].sum() + np.count_nonzero(W[members] > 5)


@cases.add
def flatnonzero(unit, members):
    return np.flatnonzero(W[members] > 5).sum()


@cases.add
def appended(unit, members):
    return np.abs(np.diff(np.append(F[members], 2.5))).sum()


@cases.add
def lower(unit, members):
    return np.tril(D[np.ix_(members, members)]).sum()


@cases.add
def taken(unit, members):
    return np.take(W, members).sum() + W.take(members).max(initial=0)


@cases.add
def placed(unit, members):
    return np.searchsorted(np.sort(DUE), READY[members], side="right").sum() + np.searchsorted(CAP, 21.0)


@cases.add
def placed_left(unit, members):
    return np.searchsorted(np.sort(DUE), READY[members]).sum()


@cases.add(close=True)
def transposed_again(unit, members):
    return D[members].T.sum(axis=0).max(initial=0) + np.transpose(C)[members, unit].sum()


@cases.refused("`.item()` of a float", at="return")
def item(unit, members):
    return F[members[0]].item() if members else 0


@cases.add
def signs(unit, members):
    return np.sign(F[members]).sum() + np.square(F[members]).sum()


@cases.add
def highest_yet(unit, members):
    return np.maximum.accumulate(W[members]).sum()


@cases.add
def weighted(unit, members):
    return np.average(F[members], weights=W[members]) if members else 0


@cases.add
def averaged(unit, members):
    return np.average(F[members]) if members else 0


@cases.add
def exclusive(unit, members):
    return (B[members] ^ (G[members] == 1)).sum()


@cases.add
def negated(unit, members):
    return (-F[members]).sum() + (~B[members]).sum() + (+W[members]).sum()


@cases.add
def isin_np(unit, members):
    return np.isin(G[members], [1, 3]).sum()


@cases.add
def median_np(unit, members):
    return np.median(W[members]) if members else 0


@cases.add
def steps(unit, members):
    return W[members][::2].sum() + F[members][::-1][:3].sum() + W[members][1:-1].sum()


@cases.add
def ellipsis(unit, members):
    return P[members][..., 0].sum() + P[members][:, 1].sum()


@cases.add
def clipped(unit, members):
    return np.clip(F[members], 0, 5).sum() + W[members].clip(2, 8).sum()


@cases.add
def minimum(unit, members):
    return np.minimum(W[members], CAPU[unit] // 9).sum() + W[members].min(initial=50)


@cases.add
def where_both(unit, members):
    return np.where(B[members], F[members], W[members]).sum()


@cases.add
def cumulated(unit, members):
    return np.cumsum(W[members]).sum() + np.cumsum(F[members]).max(initial=0)


@cases.add
def products(unit, members):
    return np.prod(G[members] + 1)


@cases.refused("a shape that is computed", at="return")
def stacked(unit, members):
    return np.hstack([W[members], G[:3]]).sum()


@cases.refused("np.vstack of something else", at="return")
def stacked_axis(unit, members):
    return np.stack([W[members], G[members]], axis=1).max(axis=1).sum()


@cases.add
def reshaped(unit, members):
    return P[members].ravel().max(initial=0) + P[members].flatten().sum()


@cases.add
def as_type(unit, members):
    return W[members].astype(float).sum() / 3 + F[members].astype(int).sum() + B[members].astype(int).sum()


@cases.add
def shape(unit, members):
    return W[members].shape[0] + P[members].shape[1] + P[members].size + P[members].ndim


@cases.add
def to_list(unit, members):
    return sum(W[members].tolist())


@cases.add
def axis_reductions(unit, members):
    return (
        VEC[members].max(axis=1, initial=0).sum()
        + VEC[members].min(axis=1, initial=9).sum()
        + VEC[members].mean(axis=1).sum()
    )


@cases.add
def axis_any(unit, members):
    return SK[:, members].any(axis=0).sum() + SK[:, members].all(axis=0).sum()


@cases.add
def axis_arg(unit, members):
    return C[:, members].argmin(axis=0).sum() + C[:, members].argmax(axis=0).sum()


@cases.refused("np.cumsum with more", at="return")
def axis_cumulated(unit, members):
    return np.cumsum(VEC[members], axis=0).sum()


@cases.refused("`sort` of a table", at="return")
def axis_sorted(unit, members):
    return np.sort(VEC[members], axis=1)[:, 0].sum()


@cases.add
def keepdims(unit, members):
    return (VEC[members] - VEC[members].max(axis=1, keepdims=True)).sum()


@cases.add
def swapped(unit, members):
    kept = W[members]
    kept[:1] = 0
    return kept.sum()


@cases.add
def row_filled(unit, members):
    grid = np.zeros((3, 4))
    for i in members:
        grid[i % 3, G[i]] += F[i]
    grid[0] = 1
    return grid.max() + grid[:, 1].sum()


@cases.add
def masked_write(unit, members):
    kept = F[members]
    kept[kept < 0] = 0
    return kept.sum()


@cases.add
def copied(unit, members):
    kept = W.copy()
    kept[members] = 0
    return kept.sum()


@cases.add
def divided(unit, members):
    return (W[members] // 3).sum() + (W[members] % 3).sum() + (F[members] / W[members]).sum()


@cases.add
def powers(unit, members):
    return (W[members] ** 2).sum() + (F[members] ** 2).sum()


@cases.add
def bits(unit, members):
    return (W[members] & 3).sum() + (W[members] | 1).sum() + (W[members] ^ 5).sum()


@cases.add
def mod_float(unit, members):
    return (F[members] % 2.5).sum() + (F[members] // 2.5).sum()


@cases.add
def rounded_np(unit, members):
    return np.round(F[members], 1).sum() + np.floor(F[members]).sum() + np.trunc(F[members]).sum()


@cases.add
def finite(unit, members):
    return np.isnan(F[members]).sum() + np.isfinite(F[members]).sum()


@cases.refused("`repeat` of numpy", at="return")
def repeated(unit, members):
    return np.repeat(W[members], 2).sum() + np.tile(W[members], 2).sum()


@cases.refused("`flip` of numpy", at="return")
def flipped(unit, members):
    return np.flip(W[members])[:2].sum()


@cases.refused("`roll` of numpy", at="return")
def rolled(unit, members):
    return np.abs(F[members] - np.roll(F[members], 1)).sum()


@cases.refused("`array_equal` of numpy", at="return")
def equal_arrays(unit, members):
    return int(np.array_equal(G[members], np.sort(G[members]))) + int((G[members] == 1).all())


@cases.add
def unpacked(unit, members):
    total = 0
    for x, y in P[members]:
        total += abs(x) + abs(y)
    return total


@cases.add
def iterated(unit, members):
    return sum(w * 2 for w in W[members]) + sum(1 for b in B[members] if b)


@cases.refused("a float as an index", at="return")
def a_float_index(unit, members):
    return W[members[0] / 2] if members else 0


@cases.add
def in_array(unit, members):
    return int(3 in G[members]) + int(unit in G[members])


@cases.add
def truth(unit, members):
    return 1 if W[members].any() else 0


@cases.refused("`percentile` of numpy", at="return")
def percentile(unit, members):
    return np.percentile(F[members], 50) if members else 0


@cases.refused("`einsum` of numpy", at="return")
def einsum_again(unit, members):
    return np.einsum("i,i->", F[members], F[members])


@cases.refused("`delete` of numpy", at="return")
def deleted(unit, members):
    return np.delete(W[members], 0).sum() if members else 0


@cases.refused("`intersect1d` of numpy", at="return")
def intersected(unit, members):
    return len(np.intersect1d(G[members], [1, 2])) + len(np.setdiff1d(G[members], [1]))
