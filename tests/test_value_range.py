"""A value out of range on an engine object is refused, not read past the tables of the scoring."""

import pytest

import optimaru.bed_allocation as ba
import optimaru.flight_crew_scheduling as fc
import optimaru.maintenance_scheduling as mt
import optimaru.meeting_scheduling as ms
import optimaru.project_job_scheduling as pj
from optimaru.bed_allocation.demo import generate_demo_data as bed_plan
from optimaru.project_job_scheduling.demo import generate_demo_data as project_schedule
from optimaru.school_timetabling import quickstart as qs


def flight_crew():
    return fc.FlightCrewSchedule(
        airports=[fc.Airport("ICN")],
        employees=[fc.Employee("E1", home_airport=0)],
        flights=[fc.Flight("F1", 0, 0, 0, 60)],
        flight_assignments=[fc.FlightAssignment("A1", flight=0)],
    )


def timetable():
    return qs.Timetable([qs.Timeslot(0, 1)], [qs.Room("R")], [qs.Lesson("L1", "Math", "T1", "1A")])


CASES = {
    # use case: (module, a problem, how many values one entity has)
    "bed_allocation": (ba, lambda: bed_plan().to_core(), lambda p: p.bed_count() + 1),
    "flight_crew_scheduling": (fc, flight_crew, lambda p: len(p.employees)),
    "maintenance_scheduling": (mt, mt.generate_demo_data, lambda p: p.crew_date_count()),
    "meeting_scheduling": (ms, ms.generate_demo_data, lambda p: p.grain_room_count()),
    "project_job_scheduling": (pj, lambda: project_schedule().to_core(), lambda p: p.value_count()),
    "school_timetabling_quickstart": (qs, timetable, lambda p: p.slot_room_count()),
}


@pytest.mark.parametrize("case", CASES)
@pytest.mark.parametrize("score", [True, False], ids=["calculate_score", "solve"])
def test_a_value_out_of_range_is_refused(case, score):
    module, build, value_count = CASES[case]

    def run(problem):
        return module.calculate_score(problem) if score else module.solve(problem, time_limit_seconds=0.05)

    problem = build()
    if score:
        module.calculate_score(problem)  # prepares once: the check has to see later writes too
    count = value_count(problem)
    values = list(problem.assignment())
    for wrong in (count, 10**6, -2):
        with pytest.raises(ValueError, match=rf"{wrong} is out of range -1\.\.{count - 1}"):
            problem.set_assignment([wrong, *values[1:]])
            run(problem)
        problem.set_assignment(values)
    for right in (-1, count - 1):
        problem.set_assignment([right, *values[1:]])
        run(problem)
