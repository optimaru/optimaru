"""A value out of range on an engine object is refused, not read past the tables of the scoring."""

import importlib

import pytest

from ._build import use_case_module


def bed_allocation():
    module = use_case_module("bed_allocation")
    demo = importlib.import_module("optimaru.bed_allocation.demo")
    return module, lambda: demo.generate_demo_data().to_core(), lambda p: p.bed_count() + 1


def flight_crew_scheduling():
    fc = use_case_module("flight_crew_scheduling")

    def build():
        return fc.FlightCrewSchedule(
            airports=[fc.Airport("ICN")],
            employees=[fc.Employee("E1", home_airport=0)],
            flights=[fc.Flight("F1", 0, 0, 0, 60)],
            flight_assignments=[fc.FlightAssignment("A1", flight=0)],
        )

    return fc, build, lambda p: len(p.employees)


def maintenance_scheduling():
    module = use_case_module("maintenance_scheduling")
    return module, module.generate_demo_data, lambda p: p.crew_date_count()


def meeting_scheduling():
    module = use_case_module("meeting_scheduling")
    return module, module.generate_demo_data, lambda p: p.grain_room_count()


def project_job_scheduling():
    module = use_case_module("project_job_scheduling")
    demo = importlib.import_module("optimaru.project_job_scheduling.demo")
    return module, lambda: demo.generate_demo_data().to_core(), lambda p: p.value_count()


def school_timetabling_quickstart():
    use_case_module("school_timetabling")
    qs = importlib.import_module("optimaru.school_timetabling.quickstart")

    def build():
        return qs.Timetable([qs.Timeslot(0, 1)], [qs.Room("R")], [qs.Lesson("L1", "Math", "T1", "1A")])

    return qs, build, lambda p: p.slot_room_count()


# Each gives the module, a function that builds a problem, and how many values one entity has.
CASES = [
    bed_allocation,
    flight_crew_scheduling,
    maintenance_scheduling,
    meeting_scheduling,
    project_job_scheduling,
    school_timetabling_quickstart,
]

# What reads the values of a problem.
CALLS = {
    "calculate_score": lambda module, problem: module.calculate_score(problem),
    "solve": lambda module, problem: module.solve(problem, time_limit_seconds=0.05),
    "explain_placements": lambda module, problem: module.explain_placements(problem),
}


@pytest.mark.parametrize("case", CASES, ids=lambda case: case.__name__)
@pytest.mark.parametrize("call", CALLS)
def test_a_value_out_of_range_is_refused(case, call):
    module, build, value_count = case()
    if not hasattr(module, call):
        pytest.skip(f"{module.__name__} has no {call}")

    problem = build()
    if call != "solve":
        CALLS[call](module, problem)  # prepares once: the check has to see later writes too
    count = value_count(problem)
    values = list(problem.assignment())
    for wrong in (count, 10**6, -2):
        # Project job scheduling refuses in set_assignment already, the others when the values are read.
        with pytest.raises(ValueError, match=rf"{wrong} is out of range -1\.\.{count - 1}"):
            problem.set_assignment([wrong, *values[1:]])
            CALLS[call](module, problem)
        problem.set_assignment(values)
    for right in (-1, count - 1):
        problem.set_assignment([right, *values[1:]])
        CALLS[call](module, problem)


def test_a_project_job_schedule_refuses_a_value_out_of_range_when_it_is_made():
    pj, build, value_count = project_job_scheduling()
    problem = build()
    count = value_count(problem)
    parts = (problem.projects, problem.resources, problem.jobs)
    allocations = problem.allocations
    pj.ProjectJobSchedule(*parts, allocations, delay_range_size=problem.delay_range_size)
    allocations[0].mode_delay = count
    with pytest.raises(ValueError, match=rf"{count} is out of range -1\.\.{count - 1}"):
        pj.ProjectJobSchedule(*parts, allocations, delay_range_size=problem.delay_range_size)
