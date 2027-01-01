"""Conversion of the quickstart model: lessons, special rooms and pins."""

import pytest

from optimaru.school_timetabling import quickstart


def test_course_expansion(problem):
    conv = quickstart.convert_problem(problem)
    table = conv.table

    assert len(table.lessons) == 40  # 2 classes x 20 weekly periods
    ids = [lesson.id for lesson in table.lessons]
    assert "C1-KOR#1" in ids and "C1-KOR#4" in ids
    assert "C2-MUS#2" in ids
    per_course: dict[str, int] = {}
    for course_id in conv.lesson_courses:
        per_course[course_id] = per_course.get(course_id, 0) + 1
    for course_id, course in conv.courses_by_id.items():
        assert per_course[course_id] == course["periods_per_week"]

    # Only teacher_ids[0] becomes the teacher.
    mus = next(l for l in table.lessons if l.id == "C1-MUS#1")
    assert mus.teacher == "T_MUS"
    assert mus.student_group == "C1"
    assert any("team-taught" in note for note in conv.notes)


def test_room_mapping(problem):
    conv = quickstart.convert_problem(problem)

    # Two home rooms and the two special rooms in use; the music room is dropped.
    assert conv.room_ids[:2] == [None, None]
    assert set(conv.room_ids[2:]) == {"R_SCI", "R_GYM"}
    assert any("R_MUSIC" in note for note in conv.notes)

    # (day 0, period 1) is timeslot 0.
    assert conv.table.teacher_unavailable["T_KOR"] == {0}


def test_the_notes_name_what_the_model_leaves_out(problem):
    problem["courses"][0]["block_periods"] = 2
    problem["class_groups"][0]["unavailable"] = [{"day": 0, "period": 1}]
    for teacher, cap in zip(
        problem["teachers"], ({"max_periods_per_week": 10}, {"max_periods_per_day": 5}, {"max_consecutive_periods": 3})
    ):
        teacher.update(cap)
    capped = ", ".join(teacher["id"] for teacher in problem["teachers"][:3])
    notes = quickstart.convert_problem(problem).notes
    assert f"block_periods is not supported and was ignored: {problem['courses'][0]['id']}" in notes
    assert "the unavailable slots of a class group are not supported and were ignored: C1" in notes
    assert any("period caps" in note and note.endswith(f"ignored: {capped}") for note in notes)


def test_missing_special_room_raises(problem):
    problem["rooms"] = [r for r in problem["rooms"] if r["room_type"] != "science lab"]
    with pytest.raises(ValueError, match="science lab"):
        quickstart.convert_problem(problem)


def test_fixed_slot_becomes_pinned_and_survives_solve(problem):
    conv = quickstart.convert_problem(problem)
    ts = conv.slot_index[(2, 3)]
    gym = conv.room_ids.index("R_GYM")
    expected = ts * len(conv.room_ids) + gym

    lessons = conv.table.lessons
    pe1 = next(l for l in lessons if l.id == "C1-PE#1")
    assert pe1.pinned and pe1.slot_room == expected
    pe2 = next(l for l in lessons if l.id == "C1-PE#2")
    assert not pe2.pinned and pe2.slot_room == -1

    pinned_index = next(i for i, l in enumerate(lessons) if l.id == "C1-PE#1")
    cfg = quickstart.SolverConfig()
    cfg.stop.time_limit_seconds = 10.0
    cfg.run.random_seed = 7
    cfg.stop.target_score = (0, float("-inf"))  # stop at the first feasible solution
    quickstart.Solver(cfg).solve(conv.table)
    assert conv.table.assignment()[pinned_index] == expected

    # The gym is assigned too.
    result = quickstart.convert_solution(conv)
    pe = [l for l in result["lessons"] if l["course_id"] == "C1-PE"]
    fixed = next(l for l in pe if l["slot"] == {"day": 2, "period": 3})
    assert fixed["room_id"] == "R_GYM"


def test_round_trip_with_room_repair(problem):
    """A hand-made assignment: courses and the matching of special rooms."""
    conv = quickstart.convert_problem(problem)
    table = conv.table
    room_count = table.room_count()
    homeroom = {"C1": 0, "C2": 1}
    sci_room = conv.room_ids.index("R_SCI")

    # C1 takes slots 0..19 in order, C2 is shifted by 4. Science is in the lab, but C2-SCI#1 is in a home room
    # at the time of C1-SCI#1, so no lab is free for it. C2-SCI#2 and #3 are in home rooms while the lab is free
    # and must get R_SCI.
    assignment = []
    next_slot = {"C1": 0, "C2": 0}
    for index, lesson in enumerate(table.lessons):
        course = conv.courses_by_id[conv.lesson_courses[index]]
        group = course["class_group_id"]
        slot = next_slot[group]
        next_slot[group] += 1
        if group == "C2":
            slot = (slot + 4) % 20
        room = homeroom[group]
        if course["subject_id"] == "SCI":
            if lesson.id == "C2-SCI#1":
                slot = 12  # the time C1-SCI#1 uses the science lab
            elif group == "C1":
                room = sci_room
        assignment.append(slot * room_count + room)
    table.set_assignment(assignment)

    result = quickstart.convert_solution(conv, wall_time_seconds=1.5)
    assert result["wall_time_seconds"] == 1.5
    assert len(result["lessons"]) == 40

    per_course: dict[str, list[dict]] = {}
    for lesson in result["lessons"]:
        per_course.setdefault(lesson["course_id"], []).append(lesson)
    for course_id, course in conv.courses_by_id.items():
        emitted = per_course[course_id]
        assert len(emitted) == course["periods_per_week"]
        for lesson in emitted:
            assert lesson["class_group_id"] == course["class_group_id"]
            assert lesson["subject_id"] == course["subject_id"]
            assert lesson["teacher_ids"] == list(course["teacher_ids"])

    assert per_course["C1-MUS"][0]["teacher_ids"] == ["T_MUS", "T_ASSIST"]

    # C1's lessons are at (day 0..4, period 1..4) in order.
    c1_slots = [(l["slot"]["day"], l["slot"]["period"]) for l in result["lessons"] if l["class_group_id"] == "C1"]
    assert c1_slots == [(d, p) for d in range(5) for p in range(1, 5)]

    # Special-room lessons get a room, the others null.
    for lesson in per_course["C1-KOR"]:
        assert lesson["room_id"] is None
    assert all(l["room_id"] == "R_SCI" for l in per_course["C1-SCI"])
    c2_rooms = sorted((l["room_id"] is None, l["room_id"] or "") for l in per_course["C2-SCI"])
    # #2 and #3 get the free lab, #1 finds it taken.
    assert c2_rooms == [(False, "R_SCI"), (False, "R_SCI"), (True, "")]
    assert any("C2-SCI" in note and "no free science lab room" in note for note in result["notes"])


def test_a_negative_ruin_recreate_weight_is_refused(problem):
    cfg = quickstart.SolverConfig()
    cfg.strategies.ruin_recreate_weight = -1
    with pytest.raises(ValueError, match="strategies.ruin_recreate_weight must be >= 0"):
        quickstart.Solver(cfg).solve(quickstart.convert_problem(problem).table)
