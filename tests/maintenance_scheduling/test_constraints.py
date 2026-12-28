"""calculate_score against hand-computed cases (more in cpp/mnt_test.cpp)."""

import optimaru.maintenance_scheduling as mnt

# 2021-02-01 (a Monday) as an epoch day.
DAY_1 = 18659
DAY_2 = DAY_1 + 1
DAY_3 = DAY_1 + 2


def schedule_of(jobs_and_assignments):
    """A scored schedule of (Job, crew_index, start_epoch or None) entries."""
    jobs = [job for job, _, _ in jobs_and_assignments]
    schedule = mnt.MaintenanceSchedule(
        DAY_1,
        DAY_1 + 28,
        [mnt.Crew("1", "Alpha crew"), mnt.Crew("2", "Beta crew")],
        jobs,
    )
    date_index = {epoch: i for i, epoch in enumerate(schedule.start_dates())}
    assignment = []
    for _, crew_index, start_epoch in jobs_and_assignments:
        if crew_index is None or start_epoch is None:
            assignment.append(-1)
        else:
            assignment.append(schedule.crew_date_of(date_index[start_epoch], crew_index))
    schedule.set_assignment(assignment)
    mnt.calculate_score(schedule)
    return schedule


def test_crew_conflict_cost_overlap_days():
    # [Mon, Thu) and [Tue, Fri) on one crew: 2 days of overlap.
    schedule = schedule_of(
        [
            (mnt.Job("1", "Downtown tunnel", 3), 0, DAY_1),
            (mnt.Job("2", "Uptown bridge", 3), 0, DAY_2),
        ]
    )
    assert schedule.score.hard == -2
    assert schedule.score.soft == 0

    schedule = schedule_of(
        [
            (mnt.Job("1", "Downtown tunnel", 3), 0, DAY_1),
            (mnt.Job("2", "Uptown bridge", 3), 1, DAY_2),
        ]
    )
    assert schedule.score.hard == 0


def test_min_start_and_max_end():
    # 2 days early; it ends on Tuesday, before its max end.
    schedule = schedule_of([(mnt.Job("1", "j", 1, min_start_date=DAY_3, max_end_date=DAY_3), 0, DAY_1)])
    assert schedule.score.hard == -2

    # Ends on Friday, 2 days after its max end (Wed).
    schedule = schedule_of([(mnt.Job("1", "j", 4, max_end_date=DAY_3), 0, DAY_1)])
    assert schedule.score.hard == -2


def test_ideal_end_date_soft_weights():
    # Ends on Wednesday, 1 day after its ideal end (Tue).
    schedule = schedule_of([(mnt.Job("1", "j", 1, ideal_end_date=DAY_2), 0, DAY_2)])
    assert schedule.score.hard == 0
    assert schedule.score.soft == -1_000_000

    # Ends on Monday, 2 days before its ideal end (Wed).
    schedule = schedule_of([(mnt.Job("1", "j", 0, ideal_end_date=DAY_3), 0, DAY_1)])
    assert schedule.score.soft == -2


def test_tag_conflict_cost():
    # 1 day x 1 shared tag. On the same crew, so also a crew conflict.
    schedule = schedule_of(
        [
            (mnt.Job("1", "t", 1, tags=["Downtown"]), 0, DAY_1),
            (mnt.Job("2", "b", 1, tags=["Downtown", "Crane"]), 0, DAY_1),
        ]
    )
    assert schedule.score.hard == -1
    assert schedule.score.soft == -1_000

    schedule = schedule_of(
        [
            (mnt.Job("1", "t", 1, tags=["Downtown"]), 0, DAY_1),
            (mnt.Job("2", "b", 1, tags=["Uptown", "Crane"]), 1, DAY_1),
        ]
    )
    assert schedule.score.soft == 0


def test_end_date_skips_weekends():
    # 5 working days from Monday end on Saturday, 6 on the next Tuesday.
    assert mnt.plus_business_days(DAY_1, 5) == DAY_1 + 5
    assert mnt.plus_business_days(DAY_1, 6) == DAY_1 + 8

    schedule = schedule_of([(mnt.Job("1", "j", 6), 0, DAY_1)])
    assert schedule.job_start_date(0) == DAY_1
    assert schedule.job_end_date(0) == DAY_1 + 8


def test_unassigned_contributes_nothing():
    schedule = schedule_of(
        [
            (mnt.Job("1", "j", 9, min_start_date=DAY_3, max_end_date=DAY_1, ideal_end_date=DAY_1), None, None),
        ]
    )
    assert schedule.score.hard == 0
    assert schedule.score.soft == 0
