"""fixed_slots -> pinned conversion (fixed_slots_cost) and pins kept after solve (canonical domain)."""

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling import convert_problem

from .conftest import solve_dict, solve_table


def test_fixed_slot_becomes_pinned_lesson(problem):
    conv = convert_problem(problem)
    lessons = conv.table.lessons
    pe1 = next(l for l in lessons if l.id == "C1-PE#1")
    assert pe1.pinned
    assert pe1.slot == conv.slot_index[(2, 3)]
    # The other PE lessons are free (they start unassigned).
    pe2 = next(l for l in lessons if l.id == "C1-PE#2")
    assert not pe2.pinned
    assert pe2.slot == -1


def test_pinned_lesson_survives_solve(problem):
    conv = convert_problem(problem)
    expected = conv.slot_index[(2, 3)]
    pinned_index = next(i for i, l in enumerate(conv.table.lessons) if l.id == "C1-PE#1")

    cfg = st.SolverConfig()
    cfg.stop.time_limit_seconds = 10.0
    cfg.run.random_seed = 7
    cfg.stop.target_score = (0, float("-inf"))  # stop at the first feasible solution
    st.Solver(cfg).solve(conv.table)

    assert conv.table.assignment()[pinned_index] == expected

    # The cell shows up in the canonical output too (gym matched -> room_id filled).
    result = st.convert_solution(conv)
    pe = [l for l in result["lessons"] if l["course_id"] == "C1-PE"]
    assert {"day": 2, "period": 3} in [l["slot"] for l in pe]
    fixed = next(l for l in pe if l["slot"] == {"day": 2, "period": 3})
    assert fixed["room_id"] == "R_GYM"


def _solved_table(problem, pin):
    """The lessons at reversed slots, so moving a pin would improve the score."""
    conv = convert_problem(problem)
    cfg = st.SolverConfig()
    cfg.stop.time_limit_seconds = 0.1
    cfg.run.random_seed = 1
    st.Solver(cfg).solve(conv.table)
    values = conv.table.assignment()[::-1]
    for index, lesson in enumerate(conv.table.lessons):
        lesson.slot = values[index]
        lesson.pinned = pin(index)
    cfg.stop.time_limit_seconds = 0.2
    cfg.run.random_seed = 2
    st.Solver(cfg).solve(conv.table)
    return values, conv.table.assignment()


def test_a_fully_pinned_timetable_is_not_moved(problem):
    values, solved = _solved_table(problem, lambda index: True)
    assert solved == values


def test_every_pin_holds_with_one_free_lesson(problem):
    values, solved = _solved_table(problem, lambda index: index != 0)
    assert solved[1:] == values[1:]


def test_a_pinned_lesson_without_a_slot_is_refused(problem):
    conv = convert_problem(problem)
    conv.table.lessons[0].pinned = True
    conv.table.lessons[0].slot = -1
    cfg = st.SolverConfig()
    cfg.stop.time_limit_seconds = 0.1
    with pytest.raises(ValueError, match="is pinned but has no value"):
        st.Solver(cfg).solve(conv.table)


# ---------------------------------------------------------------- fixed_slots of a course with a block


def one_course(fixed, periods_per_week, block, **changes) -> dict:
    """A school of one class with one course on 5 days x 4 periods; ``fixed`` are its fixed (day, period)s."""
    course = {
        "id": "C1-ART",
        "class_group_id": "C1",
        "subject_id": "ART",
        "teacher_ids": ["T"],
        "periods_per_week": periods_per_week,
        "block_periods": block,
        "fixed_slots": slots(fixed),
    }
    return {
        "calendar": {"periods_per_day": {str(day): 4 for day in range(5)}},
        "subjects": [{"id": "ART", "name": "Art"}],
        "teachers": [{"id": "T", "name": "Teacher", "subject_ids": ["ART"]}],
        "class_groups": [{"id": "C1", "name": "Class 1", "grade": 1}],
        "courses": [{**course, **changes}],
    }


def slots(times) -> list[dict]:
    return [{"day": day, "period": period} for day, period in times]


def times(lessons) -> list[tuple[int, int]]:
    return sorted((lesson["slot"]["day"], lesson["slot"]["period"]) for lesson in lessons)


def pins(converted) -> tuple[list[tuple[int, int]], list[tuple[int, int]]]:
    """The times pinned to the block's lessons and those pinned to the other lessons."""
    pinned = [lesson for lesson in converted.table.lessons if lesson.pinned]
    in_block, outside = (
        sorted(converted.timeslots[lesson.slot] for lesson in pinned if (lesson.block_group >= 0) == wanted)
        for wanted in (True, False)
    )
    return in_block, outside


#: fixed (day, period)s, periods a week, block periods -> the fixed times that are the block's
FIXED_BLOCKS = {
    "first in the week": ([(0, 1), (0, 2), (2, 3)], 3, 2, [(0, 1), (0, 2)]),
    "in the middle": ([(0, 1), (1, 3), (1, 4), (2, 2)], 4, 2, [(1, 3), (1, 4)]),
    "last in the week": ([(0, 1), (1, 3), (1, 4)], 3, 2, [(1, 3), (1, 4)]),
    "the block alone, one period free": ([(0, 1), (0, 2)], 3, 2, [(0, 1), (0, 2)]),
    "the block alone, three periods free": ([(0, 1), (0, 2)], 5, 2, [(0, 1), (0, 2)]),
    "2 + 2": ([(0, 1), (0, 2), (2, 1), (2, 2)], 4, 2, [(2, 1), (2, 2)]),
    "2 + 2 + 1": ([(0, 1), (0, 2), (2, 1), (2, 2), (4, 3)], 5, 2, [(2, 1), (2, 2)]),
    "2 + 2 of 2 + 2 + 1": ([(0, 1), (0, 2), (2, 1), (2, 2)], 5, 2, [(2, 1), (2, 2)]),
    "a triple block": ([(0, 2), (0, 3), (0, 4), (3, 1)], 4, 3, [(0, 2), (0, 3), (0, 4)]),
    "two periods of a triple block": ([(0, 2), (0, 3), (3, 1)], 4, 3, [(0, 2), (0, 3)]),
    "a run after the last period of a day": ([(0, 4), (1, 1), (1, 2), (4, 1)], 4, 2, [(1, 1), (1, 2)]),
    "one of two single periods": ([(0, 1), (2, 3)], 3, 2, [(2, 3)]),
}


@pytest.mark.parametrize(
    ("fixed", "periods_per_week", "block", "in_block"), FIXED_BLOCKS.values(), ids=FIXED_BLOCKS.keys()
)
def test_a_fixed_block_is_the_block(fixed, periods_per_week, block, in_block):
    problem = one_course(fixed, periods_per_week, block)
    assert pins(convert_problem(problem)) == (in_block, sorted(set(fixed) - set(in_block)))

    result = solve_dict(problem, time_limit_seconds=5.0, stop_at_first_feasible=True)
    assert (result["status"], result["notes"]) == ("FEASIBLE", [])
    assert set(fixed) <= set(times(result["lessons"]))
    assert len(result["lessons"]) == periods_per_week


def test_three_fixed_periods_in_a_row_hold_a_block_of_two():
    """Either half will do for the block; the daily cap has to allow the third period."""
    fixed = [(0, 1), (0, 2), (0, 3)]
    problem = one_course(fixed, 3, 2, max_periods_per_day=3)
    assert pins(convert_problem(problem)) == ([(0, 2), (0, 3)], [(0, 1)])
    assert solve_dict(problem, time_limit_seconds=0.1)["status"] == "FEASIBLE"


@pytest.mark.parametrize(("fixed", "periods_per_week"), [([(2, 3)], 3), ([(0, 1), (2, 3)], 4)])
def test_fixed_slots_the_other_lessons_can_hold_leave_the_block_free(fixed, periods_per_week):
    assert pins(convert_problem(one_course(fixed, periods_per_week, 2))) == ([], fixed)


def test_the_block_is_built_where_the_course_may_be():
    """Wednesday's periods next to the fixed one are closed, so Monday's fixed period starts the block."""
    problem = one_course([(0, 1), (2, 3)], 3, 2, forbidden_slots=slots([(2, 2), (2, 4)]))
    assert pins(convert_problem(problem)) == ([(0, 1)], [(2, 3)])
    result = solve_dict(problem, time_limit_seconds=5.0, stop_at_first_feasible=True)
    assert (result["status"], times(result["lessons"])) == ("FEASIBLE", [(0, 1), (0, 2), (2, 3)])


def test_a_fixed_slot_joins_the_block_when_there_is_no_other_place():
    open_times = {(0, 1), (2, 3), (2, 4), (4, 1)}
    closed = [(day, period) for day in range(5) for period in range(1, 5) if (day, period) not in open_times]
    problem = one_course([(2, 3)], 3, 2, forbidden_slots=slots(closed))
    assert pins(convert_problem(problem)) == ([(2, 3)], [])
    result = solve_dict(problem, time_limit_seconds=5.0, stop_at_first_feasible=True)
    assert result["status"] == "FEASIBLE" and {(2, 3), (2, 4)} <= set(times(result["lessons"]))


@pytest.mark.parametrize(
    ("fixed", "periods_per_week", "block"),
    [
        ([(0, 1), (2, 3)], 2, 2),
        ([(0, 1), (0, 3)], 2, 2),
        ([(0, 4), (1, 1)], 2, 2),  # the last period of a day and the first of the next
        ([(0, 1), (2, 2), (4, 3)], 4, 3),
    ],
    ids=["two days", "a gap", "over the end of a day", "a triple block"],
)
def test_fixed_slots_that_leave_no_block_are_reported(fixed, periods_per_week, block):
    result = solve_dict(one_course(fixed, periods_per_week, block), time_limit_seconds=0.1)
    assert result["status"] == "INFEASIBLE"
    assert f"C1-ART: its fixed_slots leave no {block} consecutive periods for its block" in result["notes"]
    assert set(fixed) <= set(times(result["lessons"]))


def test_a_timetable_with_a_fixed_block_comes_back_as_it_went_in():
    lessons = [(0, 1), (0, 2), (2, 3), (4, 1)]
    seed = {"lessons": [{"course_id": "C1-ART", "slot": slot} for slot in slots(lessons)]}
    result = solve_dict(one_course(lessons[:2], 4, 2), time_limit_seconds=0, initial_solution=seed)
    assert (result["status"], times(result["lessons"])) == ("FEASIBLE", lessons)


def test_fixing_every_period_of_a_solved_timetable_keeps_it(problem):
    """What a school does that only wants to change a few classes: every other lesson is fixed."""
    for course in problem["courses"]:
        if course["periods_per_week"] >= 3:
            course |= {"block_periods": 2, "max_periods_per_day": 2}
    _, solved = solve_table(problem, time_limit_seconds=10.0, random_seed=1, stop_at_first_feasible=True)
    assert solved["status"] == "FEASIBLE"

    placed: dict[str, list[dict]] = {}
    for lesson in solved["lessons"]:
        placed.setdefault(lesson["course_id"], []).append(lesson["slot"])
    for course in problem["courses"]:
        course["fixed_slots"] = placed[course["id"]]
    _, again = solve_table(problem, time_limit_seconds=0.1)
    assert (again["status"], again["objective_value"]) == ("FEASIBLE", solved["objective_value"])
