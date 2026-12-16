"""scripts/lcov_merge_instances.py: C++ functions counted once per place in the source.

Pure Python, no extension needed.
"""

import importlib.util
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("lcov_merge_instances", ROOT / "scripts" / "lcov_merge_instances.py")
lcov = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(lcov)


def _record(path, body):
    return f"SF:{path}\nVER:abc\n{body}end_of_record\n"


def _fields(text, tag):
    return [line.split(":", 1)[1] for line in text.splitlines() if line.startswith(tag + ":")]


def test_instances_on_one_line_become_one_function_covered_when_any_ran():
    text = "TN:\n" + _record(
        "/repo/core/optimaru/a.hpp",
        "FN:10,f<int>()\nFNDA:0,f<int>()\nFN:10,f<double>()\nFNDA:3,f<double>()\n"
        "FN:20,A::A(A const&)\nFNDA:0,A::A(A const&)\n"
        "DA:10,3\nDA:11,3\nDA:20,0\nLF:9\nLH:4\nFNF:3\nFNH:1\n",
    )
    merged = lcov.merge(text, root=Path("/repo"))
    assert _fields(merged, "SF") == ["core/optimaru/a.hpp"]
    assert _fields(merged, "FN") == ["10,f<int>()", "20,A::A(A const&)"]
    assert _fields(merged, "FNDA") == ["3,f<int>()", "0,A::A(A const&)"]
    assert _fields(merged, "FNF") == ["2"] and _fields(merged, "FNH") == ["1"]
    # LF / LH are recounted from the line records, which stay as they were.
    assert _fields(merged, "DA") == ["10,3", "11,3", "20,0"]
    assert _fields(merged, "LF") == ["3"] and _fields(merged, "LH") == ["2"]
    # The function records follow the header lines, and every record still ends.
    lines = merged.splitlines()
    assert lines[:4] == ["TN:", "SF:core/optimaru/a.hpp", "VER:abc", "FN:10,f<int>()"]
    assert lines[-1] == "end_of_record"


def test_records_of_several_files_stay_apart_and_outside_paths_stay_absolute():
    text = _record("/repo/a.hpp", "FN:5,g()\nFNDA:1,g()\nDA:5,1\n") + _record(
        "/elsewhere/b.hpp", "FN:5,g()\nFNDA:0,g()\nDA:5,0\n"
    )
    merged = lcov.merge(text, root=Path("/repo"))
    assert _fields(merged, "SF") == ["a.hpp", "/elsewhere/b.hpp"]
    assert _fields(merged, "FNDA") == ["1,g()", "0,g()"]
    assert _fields(merged, "FNH") == ["1", "0"]


def test_a_name_with_commas_keeps_them():
    merged = lcov.merge(_record("/r/x.hpp", "FN:7,h(int, int)\nFNDA:2,h(int, int)\n"), root=Path("/r"))
    assert _fields(merged, "FN") == ["7,h(int, int)"]
    assert _fields(merged, "FNDA") == ["2,h(int, int)"]
    assert _fields(merged, "LF") == ["0"]


def test_main_rewrites_the_file_in_place(tmp_path):
    path = tmp_path / "cpp.info"
    path.write_text(_record("x.hpp", "FN:1,a()\nFNDA:0,a()\nFN:1,b()\nFNDA:2,b()\n"))
    assert lcov.main(["lcov_merge_instances.py", str(path)]) == 0
    assert _fields(path.read_text(), "FNH") == ["1"]


def test_main_without_a_file_prints_the_usage(capsys):
    assert lcov.main(["lcov_merge_instances.py"]) == 2
    assert "lcov_merge_instances.py" in capsys.readouterr().err


@pytest.mark.parametrize("trailing", ["", "TN:\n"])
def test_text_after_the_last_record_is_kept(trailing):
    merged = lcov.merge(_record("x.hpp", "DA:1,1\n") + trailing, root=Path("/r"))
    assert merged.endswith("end_of_record\n" + trailing)
