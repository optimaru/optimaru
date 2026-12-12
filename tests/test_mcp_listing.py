"""Where the MCP server is listed: the Claude Code plugin marketplace of this repository and server.json.

The files are read by tools outside this repository (Claude Code, the MCP Registry's publisher), so
these tests check what those tools cannot: that the files agree with each other and with the package.
"""

from __future__ import annotations

import json
import re
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROJECT = tomllib.loads((ROOT / "pyproject.toml").read_text())["project"]
SERVER = json.loads((ROOT / "server.json").read_text())
MARKETPLACE = json.loads((ROOT / ".claude-plugin" / "marketplace.json").read_text())
START = ["uvx", "--from", "optimaru[mcp]", "optimaru-mcp"]
USE_CASES = len(list((ROOT / "optimaru").glob("*/_core.pyi")))


def test_the_start_command_is_the_package_script_with_its_extra():
    assert START[3] in PROJECT["scripts"]
    assert "mcp" in PROJECT["optional-dependencies"]
    assert START[2] == f"{PROJECT['name']}[mcp]"


def test_plugin_starts_the_server_and_passes_only_its_own_key_option():
    (entry,) = MARKETPLACE["plugins"]
    plugin_root = ROOT / entry["source"]
    plugin = json.loads((plugin_root / ".claude-plugin" / "plugin.json").read_text())
    assert plugin["name"] == entry["name"]
    # plugin.json is the manifest, so the entry must not carry what Claude Code would ignore there.
    assert not {"mcpServers", "userConfig", "version"} & set(entry)
    (server,) = plugin["mcpServers"].values()
    # The newest release at every start: without @latest uv keeps the first one it installed.
    assert [server["command"], *server["args"]] == [START[0], START[1], f"{START[2]}@latest", START[3]]
    (option,) = plugin["userConfig"]
    assert server["env"] == {"OPTIMARU_API_KEY": f"${{user_config.{option}}}"}
    assert plugin["userConfig"][option]["sensitive"] is True
    assert not plugin["userConfig"][option].get("required", False)
    assert re.fullmatch(r"\d+\.\d+\.\d+", plugin["version"])


def test_server_json_names_the_package_and_the_pypi_page_carries_its_name():
    assert len(SERVER["description"]) <= 100  # the registry's limit
    (package,) = SERVER["packages"]
    assert (package["registryType"], package["identifier"]) == ("pypi", PROJECT["name"])
    assert package["transport"] == {"type": "stdio"}
    # wheels.yml writes the released version into exactly these three places.
    version = SERVER["version"]
    assert package["version"] == version
    source, script = package["runtimeArguments"]
    assert [package["runtimeHint"], source["name"], source["value"], script["value"]] == [
        START[0],
        START[1],
        f"{START[2]}=={version}",
        START[3],
    ]
    # The registry proves ownership by this line in the PyPI description, which is docs/pypi.md.
    assert PROJECT["readme"] == "docs/pypi.md"
    marker = re.findall(r"mcp-name: (\S+)", (ROOT / "docs" / "pypi.md").read_text())
    assert marker == [SERVER["name"]]


def test_descriptions_count_the_use_cases():
    # A new count in plugin.json reaches users only when its version is raised too.
    (entry,) = MARKETPLACE["plugins"]
    plugin = json.loads((ROOT / entry["source"] / ".claude-plugin" / "plugin.json").read_text())
    for description in (entry["description"], plugin["description"], SERVER["description"]):
        assert re.findall(r"(\d+) use cases", description) == [str(USE_CASES)]


def test_server_json_lists_the_environment_a_user_sets():
    from_code = set(re.findall(r'"(OPTIMARU_[A-Z_]+)"', (ROOT / "optimaru" / "mcp" / "__init__.py").read_text()))
    # optimaru/_api.py, which the server's solve goes through, reads the key. It also reads
    # OPTIMARU_API_URL, left out on purpose: an override for our own testing, not a user's setting.
    from_code |= {"OPTIMARU_API_KEY"}
    (package,) = SERVER["packages"]
    assert {variable["name"] for variable in package["environmentVariables"]} == from_code
