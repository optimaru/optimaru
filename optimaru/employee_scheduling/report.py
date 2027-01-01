"""A roster as text and as a table."""

__all__ = ["summary", "to_dataframe"]


def summary(schedule):
    """The score and the number of shifts per employee, as text."""
    load = [0] * len(schedule.employees)
    for shift in schedule.shifts:
        if shift.employee_index >= 0:
            load[shift.employee_index] += 1
    lines = [f"score: {schedule.score}  feasible: {schedule.score.is_feasible()}"]
    for emp, n in zip(schedule.employees, load):
        lines.append(f"  {emp.name}: {n} shifts")
    return "\n".join(lines)


def to_dataframe(schedule):
    """The roster as a pandas DataFrame, one row per shift."""
    try:
        import pandas as pd
    except ImportError as exc:  # pragma: no cover
        raise ImportError("to_dataframe needs pandas: pip install pandas") from exc

    employees = schedule.employees
    rows = [
        {
            "shift": s.id,
            "start_min": s.start,
            "end_min": s.end,
            "day": s.start // 1440,
            "skill": s.required_skill,
            "employee": employees[s.employee_index].name if s.employee_index >= 0 else None,
        }
        for s in schedule.shifts
    ]
    return pd.DataFrame(rows)
