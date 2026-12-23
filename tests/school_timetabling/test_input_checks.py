"""Repeated ids, a teacher listed twice on one lesson, and fields assigned after a score."""

import copy

import pytest

import optimaru.school_timetabling as st
from optimaru.school_timetabling import quickstart
from optimaru.school_timetabling.constraints import get_constraints

from .conftest import demo_problem


@pytest.mark.parametrize(
    ("part", "label"),
    [
        ("subjects", "subject"),
        ("teachers", "teacher"),
        ("class_groups", "class"),
        ("rooms", "room"),
        ("courses", "course"),
    ],
)
def test_a_repeated_id_is_refused(part, label):
    """The tables are keyed by id: the first entry used to be dropped (a teacher's unavailable times
    and caps with it), and a repeated course id merged the two courses into one."""
    problem = demo_problem()
    problem[part].append(copy.deepcopy(problem[part][0]))
    refusal = rf"duplicate {label} ids: \['{problem[part][0]['id']}'\]"
    with pytest.raises(ValueError, match=refusal):
        st.convert_problem(problem)
    with pytest.raises(ValueError, match=refusal):  # the quickstart converter keys by id too
        quickstart.convert_problem(problem)


def test_a_course_id_that_is_also_a_parallel_group_name_is_refused():
    """Groups are keyed by parallel_group name, lone courses by id: the two used to merge."""
    problem = demo_problem()
    other = problem["courses"][1]["id"]
    problem["courses"][0]["parallel_group"] = other
    with pytest.raises(ValueError, match=rf"\[{other}\] the course id is also a parallel_group name"):
        st.convert_problem(problem)
    # A group may be named like one of its own members' ids only if that member is in the group.
    problem["courses"][0]["parallel_group"] = "G1"
    assert "G1" in [group.key for group in st.convert_problem(problem).groups]


def repeated_teacher_table() -> st.Timetable:
    """A merged parallel group whose two sections share teacher 0, and another lesson of teacher 0."""
    table = st.Timetable([0, 0, 1, 1], [1, 2, 1, 2], [st.Lesson("A#1", 0, 0, [0, 0]), st.Lesson("B#1", 1, 1, [0])])
    table.teacher_count = 1
    table.class_count = 2
    return table


def test_a_teacher_listed_twice_clashes_alike_on_every_path():
    """convert_problem keeps a teacher once per parallel section they take, so the merged lesson
    clashes with itself: C(n, 2) per (teacher, slot), on the full and the incremental paths."""
    table = repeated_teacher_table()
    table.set_assignment([0, 0])
    assert st.calculate_score(table).hard == -3
    assert sum(st.constraint_costs(table)["teacher_conflict_cost"]["costs"]) == 3.0
    table.set_assignment([0, 1])
    assert st.calculate_score(table).hard == -1
    assert sum(st.constraint_costs(table)["teacher_conflict_cost"]["costs"]) == 1.0
    # The default set, the same as picks, and a name picked twice, each checked against a full recompute at every step.
    twice = [st.TeacherConflictCost(), st.TeacherConflictCost(), st.UnassignedLessonsCost()]
    for constraints, hard in ((None, -1), (get_constraints(), -1), (twice, -2)):
        solved = repeated_teacher_table()
        st.solve(solved, time_limit_seconds=0.3, random_seed=1, full_assert=True, constraints=constraints)
        assert solved.score.hard == hard


def test_a_field_assigned_after_a_score_is_prepared_again():
    table = st.Timetable([0, 0], [1, 3], [st.Lesson("A#1", 0, 0, [0], slot=0), st.Lesson("B#1", 0, 1, [0], slot=1)])
    gap = st.calculate_score(table)
    assert table.prepared
    table.period_of_slot = [1, 2]  # the two lessons are now back to back
    fresh = st.Timetable([0, 0], [1, 2], [st.Lesson("A#1", 0, 0, [0], slot=0), st.Lesson("B#1", 0, 1, [0], slot=1)])
    assert st.calculate_score(table).soft == st.calculate_score(fresh).soft > gap.soft
    # More lessons, classes and teachers than the tables of the first score held.
    table.lessons = [st.Lesson(f"L{i}", i, i, [i], slot=0) for i in range(300)]
    assert st.calculate_score(table).hard == 0
    assert sum(st.constraint_costs(table)["class_conflict_cost"]["costs"]) == 0.0


def test_a_quickstart_field_assigned_after_a_score_is_prepared_again():
    from optimaru.school_timetabling import quickstart as qs

    def table(teacher: str) -> "qs.Timetable":
        return qs.Timetable(
            [qs.Timeslot(0, 1), qs.Timeslot(0, 2)],
            [qs.Room("R1"), qs.Room("R2")],
            [qs.Lesson("a", "Math", "T1", "G1"), qs.Lesson("b", "Art", teacher, "G2")],
        )

    scored = table("T2")
    scored.set_assignment([0, 1])  # both in the first timeslot, in two rooms
    assert qs.calculate_score(scored).hard == 0
    lessons = table("T1").lessons
    for lesson, value in zip(lessons, [0, 1]):
        lesson.slot_room = value
    scored.lessons = lessons  # the same teacher on both now
    assert qs.calculate_score(scored).hard == -1
