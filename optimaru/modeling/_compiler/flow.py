"""The variables of a function: which assignments of a name can be the one that a read of it sees.

A name can stand for several things in turn (``i`` in two loops, ``route`` before and after a depot is
added), and each of them has a type of its own. So a variable here is not a name but a `Variable`: the
assignments that some read cannot tell apart.
"""

from __future__ import annotations

import ast
import functools
from collections.abc import Iterable, Iterator

__all__ = ["CHANGING", "DoesMore", "Flow", "Refused", "Variable", "flow_of", "free_names"]

#: Methods that change the list, dict or set they are called on.
CHANGING = frozenset(
    "append extend insert pop remove clear sort reverse add discard update setdefault popitem appendleft popleft "
    "subtract difference_update intersection_update symmetric_difference_update fill itemset partition put resize".split()
)
#: Functions that change the list they get first.
_CHANGING_FUNCTIONS = frozenset(
    "heapify heappop heappush heappushpop heapreplace insort insort_left insort_right at".split()
)
_COMPREHENSIONS = (ast.ListComp, ast.SetComp, ast.DictComp, ast.GeneratorExp)
_FUNCTIONS = (ast.FunctionDef, ast.Lambda)


class Refused(Exception):
    """A part of a function that has no translation."""

    def __init__(self, message: str, node: ast.AST | None = None) -> None:
        super().__init__(message)
        self.message, self.node = message, node


class DoesMore(Refused):
    """A call that Python cannot be asked about beforehand: it does more than answer, or never answers the same."""


class Variable:
    """Assignments of one name that share a variable of the compiled function."""

    def __init__(self, name: str) -> None:
        self.name = name
        self.assigned = 0  # by how many assignments
        self.unset = False  # it can be read before it is assigned
        self.changed = False  # the list, dict or set in it is changed in place
        self.grown = False  # and by += and the like, if it is one
        self.wide = False  # it is not only read in the block that assigns it
        self.reads = 0  # by how many names
        self.again = False  # a loop in that block reads it
        self.block: tuple[int, ...] = ()  # the statement lists around its assignment
        self.same: Variable | None = None

    def root(self) -> Variable:
        found = self
        while found.same is not None:
            found = found.same
        return found

    @property
    def constant(self) -> bool:
        """It is one value from its assignment to the end of that block."""
        return self.assigned == 1 and not (self.unset or self.changed or self.wide)


# In the state of a name, next to the variables that can be the one it has.
_UNSET = Variable("")
_SHARED = Variable("")  # what it has is held by something else too

_State = dict[str, frozenset[Variable]]


@functools.lru_cache(maxsize=512)
def flow_of(node: ast.FunctionDef | ast.Lambda) -> Flow:
    return Flow(node)


class Flow:
    """The variables of one function; `variable` has the one of each name in it."""

    def __init__(self, node: ast.FunctionDef | ast.Lambda) -> None:
        self.names = set(_assigned(node))
        self.free: set[str] = set()  # read here, assigned outside
        self.captured: dict[str, Variable] = {}  # read by functions inside this one, so one variable each
        self.held: set[ast.AST] = set()  # the += of names whose value something else can hold too
        self.changes: set[str] = set()  # assigned outside, changed in place here
        self._variables: dict[ast.AST, Variable] = {}
        self._block_of: tuple[int, ...] = ()
        self._loop_blocks: set[int] = set()
        self._loops: list[tuple[list[_State], list[_State]]] = []  # the states at break and at continue
        state: _State = {}
        for argument in _arguments(node):
            state = self._assign(argument, argument.arg, state)
        if isinstance(node, ast.Lambda):
            self._read(node.body, state)
            self.returns = False  # by reaching its end
        else:
            self.returns = self._block(node.body, state) is not None

    def variable(self, node: ast.AST) -> Variable | None:
        """Of a name that is read or assigned, a parameter, an import or a nested function; of +=, what it reads."""
        found = self._variables.get(node)
        return found and found.root()

    # -- statements: the state after them, None when nothing gets there ----------------------------------------------

    def _block(self, statements: list[ast.stmt], state: _State | None) -> _State | None:
        around, self._block_of = self._block_of, (*self._block_of, id(statements))
        for statement in statements:
            if state is None:
                break
            state = self._statement(statement, state)
        self._block_of = around
        return state

    def _statement(self, node: ast.stmt, state: _State) -> _State | None:
        match node:
            case ast.Assign():
                state = self._later(node.value, self._read(node.value, state))
                held = [name for name in _held(node.value) if name.id in self.names]
                for target in node.targets:
                    state = self._target(target, state)
                    if "defaultdict" in ast.unparse(node.value):  # which changes when it is read
                        state = self._change(target, state)
                for name in held + (node.targets if held or len(node.targets) > 1 else []):
                    state = self._share(name, state)
                return state
            case ast.AnnAssign(value=None):
                return state
            case ast.AnnAssign():
                return self._target(node.target, self._later(node.value, self._read(node.value, state)))
            case ast.AugAssign():
                if isinstance(node.target, ast.Name):
                    self._see(node, node.target.id, state)  # what it reads can be another variable than it assigns
                    self._variables[node].root().grown = True
                    if _SHARED in state.get(node.target.id, ()):
                        self.held.add(node)
                state = self._read(node.value, self._read(node.target, state))
                return self._target(node.target, state)
            case ast.If():
                state = self._read(node.test, state)
                return _merged(self._block(node.body, state), self._block(node.orelse, state))
            case ast.For() | ast.While():
                return self._loop(node, state)
            case ast.Return():
                if node.value is not None:
                    self._read(node.value, state)
                return None
            case ast.Raise():
                return None
            case ast.Break():
                self._loops[-1][0].append(state)
                return None
            case ast.Continue():
                self._loops[-1][1].append(state)
                return None
            case ast.FunctionDef(decorator_list=[]):
                for part in (*node.args.defaults, *filter(None, node.args.kw_defaults)):
                    state = self._read(part, state)
                return self._assign(node, node.name, self._capture(node, state))
            case ast.Import() | ast.ImportFrom():
                for alias in node.names:
                    state = self._assign(alias, alias.asname or alias.name.partition(".")[0], state)
                return state
            case ast.Delete():
                for target in node.targets:
                    if not isinstance(target, ast.Subscript):
                        raise Refused("`del` of a name", node)
                    state = self._target(target, state)
                return state
            case ast.Expr() | ast.Assert() | ast.Pass():
                for part in ast.iter_child_nodes(node):
                    state = self._read(part, state)
                return state
        raise Refused(f"`{_KEYWORDS.get(type(node), type(node).__name__)}`", node)

    def _loop(self, node: ast.For | ast.While, state: _State) -> _State | None:
        if isinstance(node, ast.For):
            state = self._later(node.iter, self._read(node.iter, state))
        while True:
            broken, continued = [], []
            self._loops.append((broken, continued))
            self._loop_blocks.add(id(node.body))
            around, self._block_of = self._block_of, (*self._block_of, id(node.body))
            begun = self._target(node.target, state) if isinstance(node, ast.For) else self._read(node.test, state)
            self._block_of = around
            again = _merged(state, self._block(node.body, begun), *continued)
            self._loops.pop()
            if again == state:
                break
            state = again
        if isinstance(node, ast.While):
            state = None if isinstance(node.test, ast.Constant) and node.test.value else begun
        return _merged(self._block(node.orelse, state), *broken)

    def _target(self, node: ast.expr, state: _State) -> _State:
        match node:
            case ast.Name():
                return self._assign(node, node.id, state)
            case ast.Tuple() | ast.List():
                for part in node.elts:
                    state = self._target(part, state)
                return state
            case ast.Starred():
                return self._target(node.value, state)
            case ast.Subscript():
                state = self._read(node.slice, self._read(node.value, state))
                return self._change(node.value, state)
        raise Refused("an attribute is assigned", node)

    def _assign(self, node: ast.AST, name: str, state: _State) -> _State:
        if node not in self._variables:
            self._variables[node] = variable = Variable(name)
            variable.assigned, variable.block = 1, self._block_of
        if name in self.captured:
            self._join(self.captured[name], self._variables[node])
        return {**state, name: frozenset([self._variables[node]])}

    # -- expressions ---------------------------------------------------------------------------------------------------

    def _read(self, node: ast.AST, state: _State) -> _State:
        """`state` after the expression, which only ``:=`` changes."""
        for part in _outside(node):
            match part:
                case ast.Name(ctx=ast.Load()) if part.id in self.names:
                    self._see(part, part.id, state)
                case ast.Name(ctx=ast.Load()):
                    self.free.add(part.id)
                case ast.NamedExpr():
                    # It may not have run (after `and`, in a comprehension): the name can still be what it was.
                    name = part.target.id
                    before = state.get(name, frozenset([_UNSET]))
                    state = self._assign(part.target, name, state)
                    self._variables[part.target].root().wide = True
                    state = {**state, name: state[name] | before}
                case ast.Lambda():
                    state = self._capture(part, state)
                case ast.Call(func=ast.Attribute() as method) if method.attr in CHANGING:
                    state = self._change(method.value, state)
                    for argument in part.args if method.attr not in ("extend", "update") else ():
                        for name in _held(argument):
                            state = self._share(name, state)
                case ast.Call(func=ast.Name(id=name) | ast.Attribute(attr=name), args=[changed, *others]) if (
                    name in _CHANGING_FUNCTIONS
                ):
                    state = self._change(changed, state)
                    for held in (held for argument in others for held in _held(argument)):
                        state = self._share(held, state)
                case ast.List() | ast.Tuple() | ast.Dict():
                    for element in part.values if isinstance(part, ast.Dict) else part.elts:
                        for name in _held(element):
                            state = self._share(name, state)
        return state

    def _see(self, node: ast.AST, name: str, state: _State) -> None:
        first = node not in self._variables
        seen = state.get(name, frozenset([_UNSET]))
        variables = [variable for variable in seen if variable is not _UNSET and variable is not _SHARED]
        if not variables:  # certainly unset
            self._variables.setdefault(node, Variable(name)).root().unset = True
            return
        for variable in variables:
            self._join(variables[0], variable)
        self._join(self._variables.setdefault(node, variables[0]), variables[0])
        variable = variables[0].root()
        variable.unset |= _UNSET in seen
        variable.reads += first
        inside = self._block_of[len(variable.block) :]
        variable.wide |= self._block_of[: len(variable.block)] != variable.block
        variable.again |= not self._loop_blocks.isdisjoint(inside)

    def _join(self, a: Variable, b: Variable) -> None:
        a, b = a.root(), b.root()
        if a is not b:
            b.same = a
            a.assigned += b.assigned
            a.unset |= b.unset
            a.changed |= b.changed
            a.grown |= b.grown
            a.wide |= b.wide
            a.again |= b.again
            a.reads += b.reads

    def _capture(self, node: ast.FunctionDef | ast.Lambda, state: _State) -> _State:
        """A function inside sees what a name has when it is called, whichever assignment that is from."""
        inner = flow_of(node)
        for name in inner.changes:
            if name in self.names:
                raise Refused(f"`{name}` is changed by a function inside", node)
            self.changes.add(name)
        for name in inner.free:
            self._keep(name, state)
        return state

    def _keep(self, name: str, state: _State) -> None:
        """Something reads the name later, so it is one variable."""
        if name not in self.names:
            self.free.add(name)
            return
        shared = self.captured.setdefault(name, Variable(name))
        shared.root().wide = True
        for assigned, variable in self._variables.items():
            if variable.name == name and not isinstance(getattr(assigned, "ctx", None), ast.Load):
                self._join(shared, variable)
        if _UNSET in state.get(name, (_UNSET,)):
            shared.root().unset = True

    def _later(self, node: ast.expr, state: _State) -> _State:
        """The names in a generator expression that nobody has gone through yet are read when somebody does."""
        waiting: list[tuple[ast.AST, bool]] = [(node, False)]
        while waiting:
            part, consumed = waiting.pop()
            if isinstance(part, ast.GeneratorExp) and not consumed:
                now = set(ast.walk(part.generators[0].iter))
                for name in _outside(part):
                    if isinstance(name, ast.Name) and name not in now:
                        self._keep(name.id, state)
            consumer = isinstance(part, ast.Call) and isinstance(part.func, ast.Name) and part.func.id in _CONSUMERS
            waiting += [(inner, consumer) for inner in ast.iter_child_nodes(part)]
        return state

    def _change(self, node: ast.expr, state: _State) -> _State:
        """The container `node` is changed in place."""
        while not isinstance(node, ast.Name):
            match node:
                case ast.Subscript() | ast.Attribute():
                    node = node.value
                case ast.Call(func=ast.Attribute()):  # .setdefault(key, []).append(item)
                    node = node.func.value
                case _:
                    return state  # nobody else has it
        if node.id not in self.names:
            self.changes.add(node.id)
            return state
        for variable in state.get(node.id, ()):
            if variable is _SHARED:
                raise Refused(f"`{node.id}` is changed while something else holds it too", node)
            variable.root().changed = True
        return state

    def _share(self, node: ast.expr, state: _State) -> _State:
        if not isinstance(node, ast.Name) or node.id not in state:
            return state
        return {**state, node.id: state[node.id] | {_SHARED}}


#: Go through all of an iterator before they answer.
_CONSUMERS = frozenset("all any dict frozenset list max min set sorted sum tuple".split())
_KEYWORDS = {
    ast.Try: "try",
    ast.With: "with",
    ast.Match: "match",
    ast.Global: "global",
    ast.Nonlocal: "nonlocal",
    ast.ClassDef: "class",
}


def _held(node: ast.expr) -> Iterator[ast.Name]:
    """The names whose object an expression can answer."""
    match node:
        case ast.Name(ctx=ast.Load()):
            yield node
        case ast.IfExp():
            yield from (*_held(node.body), *_held(node.orelse))
        case ast.BoolOp():
            for value in node.values:
                yield from _held(value)
        case ast.NamedExpr():
            yield from _held(node.value)


def _merged(*states: _State | None) -> _State | None:
    reached = [state for state in states if state is not None]
    if len(reached) < 2:
        return reached[0] if reached else None
    unset = frozenset([_UNSET])
    return {
        name: frozenset().union(*(state.get(name, unset) for state in reached))
        for name in dict.fromkeys(name for state in reached for name in state)
    }


def _arguments(node: ast.FunctionDef | ast.Lambda) -> Iterable[ast.arg]:
    arguments = node.args
    if arguments.vararg or arguments.kwarg:
        raise Refused("`*args` or `**kwargs` among the parameters", node)
    return (*arguments.posonlyargs, *arguments.args, *arguments.kwonlyargs)


def _assigned(node: ast.FunctionDef | ast.Lambda) -> Iterator[str]:
    """The names a function assigns, which makes them its own."""
    for argument in _arguments(node):
        yield argument.arg
    waiting: list[ast.AST] = [node.body] if isinstance(node, ast.Lambda) else list(node.body)
    while waiting:
        part = waiting.pop()
        match part:
            case ast.FunctionDef():
                yield part.name
                continue
            case ast.Lambda():
                continue
            case ast.Name(ctx=ast.Store()):
                yield part.id
            case ast.alias():
                yield part.asname or part.name.partition(".")[0]
        if isinstance(part, _COMPREHENSIONS):  # its targets are its own; what := assigns in it is not
            waiting += [inner for inner in ast.walk(part) if isinstance(inner, ast.NamedExpr)]
        elif isinstance(part, ast.NamedExpr):
            yield part.target.id
            waiting.append(part.value)
        else:
            waiting += ast.iter_child_nodes(part)


def _outside(node: ast.AST, hidden: frozenset[str] = frozenset()) -> Iterator[ast.AST]:
    """The nodes of an expression, without the names its comprehensions assign and without the inside of a lambda."""
    if isinstance(node, _COMPREHENSIONS):
        for generator in node.generators:
            yield from _outside(generator.iter, hidden)
            hidden |= {part.id for part in ast.walk(generator.target) if isinstance(part, ast.Name)}
            for test in generator.ifs:
                yield from _outside(test, hidden)
        for part in (node.key, node.value) if isinstance(node, ast.DictComp) else (node.elt,):
            yield from _outside(part, hidden)
        return
    if isinstance(node, ast.Lambda):
        for default in (*node.args.defaults, *filter(None, node.args.kw_defaults)):
            yield from _outside(default, hidden)
        for name in ast.walk(node.body):
            if isinstance(name, ast.Name) and name.id in flow_of(node).free and name.id not in hidden:
                yield name
        yield node
        return
    if not (isinstance(node, ast.Name) and node.id in hidden):
        for part in ast.iter_child_nodes(node):
            yield from _outside(part, hidden)
        yield node


@functools.lru_cache(maxsize=4096)
def free_names(node: ast.expr) -> tuple[ast.Name, ...]:
    """The first read of every name an expression reads and does not assign itself."""
    found: dict[str, ast.Name] = {}
    for part in _outside(node):
        if isinstance(part, ast.Name) and isinstance(part.ctx, ast.Load):
            found.setdefault(part.id, part)
    return tuple(found.values())
