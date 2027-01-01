"""`bed_allocation_cpsat/dump_instances.py` writes what its docstring says."""

from bed_allocation_cpsat import benchmark, dump_instances


def test_the_demo_ward_is_written_in_the_documented_order(tmp_path):
    plan = benchmark.instances()["demo"]()
    dump_instances.dump(plan, tmp_path / "demo.batxt")
    lines = (tmp_path / "demo.batxt").read_text().splitlines()
    assert lines[0] == "BA1"
    start = 1
    for name, rows in (
        ("departments", plan.departments),
        ("rooms", plan.rooms),
        ("beds", plan.beds),
        ("stays", plan.stays),
    ):
        assert lines[start] == f"{name} {len(rows)}"
        assert [line.split()[0] for line in lines[start + 1 : start + 1 + len(rows)]] == [row.id for row in rows]
        start += 1 + len(rows)
    assert start == len(lines)
