"""scripts/catalog.py: a new constraint is its header; the class and the row in the guide are written from it."""

import runpy
import shutil
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
CATALOG = runpy.run_path(str(ROOT / "scripts" / "catalog.py"))
HEADER = """
namespace es {{
struct ShortWeekCost final : {base} {{
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;
    static constexpr bool kInDefaults = false;
    static constexpr const char* kDescription =
            "Weeks with \\"too little\\" work, "
            "0 | none.";
}};
}}  // namespace es
"""


@pytest.mark.parametrize(
    ("base", "python_base"), [("EsUnitConstraint", "_Scoped"), ("EsGlobalConstraint", "Constraint")]
)
def test_a_header_is_enough(tmp_path, base, python_base):
    package, docs = tmp_path / "optimaru" / "employee_scheduling", Path("docs/use-cases/employee-scheduling/README.md")
    shutil.copytree(ROOT / "optimaru" / "employee_scheduling", package, ignore=shutil.ignore_patterns("*.so"))
    (tmp_path / docs).parent.mkdir(parents=True)
    shutil.copy(ROOT / docs, tmp_path / docs)
    CATALOG["update_python"](package.parent)
    before = (tmp_path / docs).read_text(encoding="utf-8")
    (package / "cpp/es/score/constraint/short_week_cost.hpp").write_text(HEADER.format(base=base), encoding="utf-8")

    assert CATALOG["update_python"](package.parent) == [package / "_catalog.py", tmp_path / docs]
    written = (package / "_catalog.py").read_text(encoding="utf-8")
    assert f"class ShortWeekCost({python_base}):" in written
    assert "in_defaults = False" in written and "short_week_cost = ShortWeekCost()" in written
    row = '| `short_week_cost` | `ShortWeekCost` | soft | 1 | Weeks with "too little" work, 0 \\| none. |\n'
    after = (tmp_path / docs).read_text(encoding="utf-8")
    assert after.replace(row, "") == before != after
    assert after.index(row) > after.index("`max_consecutive_days_cost`")  # the table of the opt-in ones
