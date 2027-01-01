"""The text summary of a roster."""

from optimaru.employee_scheduling.demo import make_random_roster
from optimaru.employee_scheduling.report import summary


def test_the_summary_counts_the_shifts_of_each_employee():
    roster = make_random_roster(days=1, shifts_per_day=3, employees=2)
    assert summary(roster).splitlines()[1:] == ["  Employee 0: 0 shifts", "  Employee 1: 0 shifts"]
    roster.shifts[0].employee_index = 1
    roster.shifts[2].employee_index = 1
    lines = summary(roster).splitlines()
    assert lines[0].startswith(f"score: {roster.score}  feasible: ")
    assert lines[1:] == ["  Employee 0: 0 shifts", "  Employee 1: 2 shifts"]
