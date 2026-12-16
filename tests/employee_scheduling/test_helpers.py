"""optimaru.employee_scheduling.helpers: the random roster and its text summary."""

from optimaru.employee_scheduling.helpers import make_random_roster, summary


def test_the_summary_counts_the_shifts_of_each_employee():
    roster = make_random_roster(days=1, shifts_per_day=3, employees=2)
    assert summary(roster).splitlines()[1:] == ["  Employee 0: 0 shifts", "  Employee 1: 0 shifts"]
    roster.shifts[0].employee_index = 1
    roster.shifts[2].employee_index = 1
    lines = summary(roster).splitlines()
    assert lines[0].startswith(f"score: {roster.score}  feasible: ")
    assert lines[1:] == ["  Employee 0: 0 shifts", "  Employee 1: 2 shifts"]


def test_a_random_roster_follows_its_seed():
    def shape(roster):
        return [(e.name, sorted(e.skills)) for e in roster.employees], [s.required_skill for s in roster.shifts]

    assert shape(make_random_roster(seed=3)) == shape(make_random_roster(seed=3))
    assert len(make_random_roster(days=2, shifts_per_day=4).shifts) == 8
