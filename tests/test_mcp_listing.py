"""Where the MCP server is listed: the Claude Code plugin marketplace of this repository and server.json.

The files are read by tools outside this repository (Claude Code, the MCP Registry's publisher), so
these tests check what those tools cannot: that the files agree with each other and with the package.
"""

from __future__ import annotations

import json
import os
import re
import runpy
import sys
import tomllib
import types
from pathlib import Path

from packaging.specifiers import SpecifierSet
from packaging.version import Version

ROOT = Path(__file__).resolve().parent.parent
PROJECT = tomllib.loads((ROOT / "pyproject.toml").read_text())["project"]
SERVER = json.loads((ROOT / "server.json").read_text())
MARKETPLACE = json.loads((ROOT / ".claude-plugin" / "marketplace.json").read_text())
START = ["uvx", "--from", "optimaru[mcp]", "optimaru-mcp"]
USE_CASES = len(list((ROOT / "optimaru").glob("*/_core.pyi")))
PLUGINS = {entry["name"]: entry for entry in MARKETPLACE["plugins"]}
#: The hosted MCP server of the optimaru API (described in optimaru/server's API_SPEC.md).
HOSTED = "https://app.optimaru.com/api/mcp"
#: The privacy policy the directory lists for both plugins (optimaru/homepage).
PRIVACY = "https://optimaru.com/en/privacy/"
#: The contact page the directory lists as both plugins' support (optimaru/homepage).
SUPPORT = "https://optimaru.com/en/contact/"
#: The terms of service the directory lists for both plugins (optimaru/homepage).
TERMS = "https://optimaru.com/en/terms/"


def test_the_start_command_is_the_package_script_with_its_extra():
    assert START[3] in PROJECT["scripts"]
    assert "mcp" in PROJECT["optional-dependencies"]
    assert START[2] == f"{PROJECT['name']}[mcp]"


def test_plugin_runs_its_own_file_from_its_lockfile_and_passes_only_its_key_option():
    entry = PLUGINS["optimaru"]
    plugin_root = ROOT / entry["source"]
    plugin = json.loads((plugin_root / ".claude-plugin" / "plugin.json").read_text())
    assert plugin["name"] == entry["name"]
    # plugin.json is the manifest, so the entry must not carry what Claude Code would ignore there.
    assert not {"mcpServers", "userConfig", "version"} & set(entry)
    (server,) = plugin["mcpServers"].values()
    # The directory's reviewers accept Python only this way: uv, a file of the plugin, a committed lock.
    root = "${CLAUDE_PLUGIN_ROOT}"
    assert server["command"] == "uv"
    assert server["args"][:5] == ["run", "--directory", root, "--project", root]
    assert {"--frozen", "--isolated", "--no-build", "--no-config", "--no-python-downloads"} <= set(server["args"])
    assert server["args"][-1] == f"{root}/server.py"
    assert "optimaru.mcp" in (plugin_root / "server.py").read_text()
    # The directory refuses a [build-system] or [tool] table, a dynamic field or a path dependency here.
    assert set(tomllib.loads((plugin_root / "pyproject.toml").read_text())) == {"project"}
    (option,) = plugin["userConfig"]
    # The directory accepts an option handed over only as CLAUDE_PLUGIN_OPTION_<NAME>; server.py
    # moves it to the name the package reads, overwriting one from the user's shell.
    assert server["env"] == {f"CLAUDE_PLUGIN_OPTION_{option.upper()}": f"${{user_config.{option}}}"}
    assert plugin["userConfig"][option]["sensitive"] is True
    assert not plugin["userConfig"][option].get("required", False)
    assert re.fullmatch(r"\d+\.\d+\.\d+", plugin["version"])
    assert (plugin_root / plugin["icon"]).read_bytes().startswith(b"\x89PNG")


def test_plugin_server_takes_only_the_option_as_its_key(monkeypatch):
    # server.py imports the package's server after setting the environment; a stand-in records it.
    seen = {}
    stand_in = types.ModuleType("optimaru.mcp")
    stand_in.main = lambda: None
    monkeypatch.setitem(sys.modules, "optimaru.mcp", stand_in)
    start = ROOT / PLUGINS["optimaru"]["source"] / "server.py"
    for option, expected in (("om_live_option", "om_live_option"), (None, "")):
        monkeypatch.setenv("OPTIMARU_API_KEY", "om_live_shell")
        monkeypatch.setenv("OPTIMARU_API_URL", "https://elsewhere.example")
        if option is None:
            monkeypatch.delenv("CLAUDE_PLUGIN_OPTION_API_KEY", raising=False)
        else:
            monkeypatch.setenv("CLAUDE_PLUGIN_OPTION_API_KEY", option)
        runpy.run_path(str(start), run_name="not_main")
        seen[option] = (
            os.environ["OPTIMARU_API_KEY"],
            "CLAUDE_PLUGIN_OPTION_API_KEY" in os.environ,
            "OPTIMARU_API_URL" in os.environ,
        )
        assert seen[option] == (expected, False, False)


def test_the_marketplace_lists_the_local_and_the_hosted_plugin_once_each():
    assert len(PLUGINS) == len(MARKETPLACE["plugins"])
    assert set(PLUGINS) == {"optimaru", "optimaru-cloud"}


def test_the_cloud_plugin_reaches_the_hosted_server_with_the_key_it_requires():
    entry = PLUGINS["optimaru-cloud"]
    plugin_root = ROOT / entry["source"]
    plugin = json.loads((plugin_root / ".claude-plugin" / "plugin.json").read_text())
    assert plugin["name"] == entry["name"]
    assert not {"mcpServers", "userConfig", "version"} & set(entry)
    # Nothing runs on the user's machine: no command, no files but the manifest, the icon and the README.
    (server,) = plugin["mcpServers"].values()
    assert server == {"type": "http", "url": HOSTED, "headers": {"X-API-Key": "${user_config.api_key}"}}
    assert sorted(path.name for path in plugin_root.rglob("*") if path.is_file()) == [
        "README.md",
        "icon.png",
        "plugin.json",
    ]
    (option,) = plugin["userConfig"]
    assert option == "api_key"
    assert plugin["userConfig"][option]["sensitive"] is True
    assert plugin["userConfig"][option]["required"] is True
    assert re.fullmatch(r"\d+\.\d+\.\d+", plugin["version"])
    assert (plugin_root / plugin["icon"]).read_bytes().startswith(b"\x89PNG")
    assert entry["description"] == plugin["description"]
    assert HOSTED in (ROOT / "docs" / "ai-assistants.md").read_text()
    assert HOSTED in (plugin_root / "README.md").read_text()


def test_each_plugin_folder_carries_its_readme_and_license():
    # The directory reads both from the plugin folder, not the repository root, and counts the
    # README's words outside code blocks (at least 40). The README must say what the plugin runs,
    # sends and fetches.
    for entry in PLUGINS.values():
        plugin_root = ROOT / entry["source"]
        plugin = json.loads((plugin_root / ".claude-plugin" / "plugin.json").read_text())
        assert plugin["license"] == PROJECT["license"]
        assert plugin["privacyPolicyUrl"] == PRIVACY
        assert plugin["supportUrl"] == SUPPORT
        assert plugin["termsOfServiceUrl"] == TERMS
        assert plugin["documentationUrl"] == plugin["homepage"]
        readme = (plugin_root / "README.md").read_text()
        assert plugin["homepage"] in readme
        readme = re.sub(r"```.*?```", "", readme, flags=re.S)
        assert len(readme.split()) >= 40
        assert "## What it" in readme


def test_plugin_lock_pins_one_released_optimaru_with_the_mcp_extra():
    entry = PLUGINS["optimaru"]
    plugin_root = ROOT / entry["source"]
    plugin_project = tomllib.loads((plugin_root / "pyproject.toml").read_text())["project"]
    (pin,) = plugin_project["dependencies"]
    name, version = pin.split("==")
    assert name == START[2]
    lock_text = (plugin_root / "uv.lock").read_text()
    locked = {package["name"]: package for package in tomllib.loads(lock_text)["package"]}
    assert locked[PROJECT["name"]]["version"] == version
    assert "mcp" in locked  # the extra's SDK is in the lock
    # The pin is a release that exists: this checkout's version, or an earlier one while a release is being cut.
    assert Version(version) <= Version(PROJECT["version"])
    # uv runs with --no-build, so the plugin accepts only the Pythons the pinned release has wheels for.
    wheels = {f"3.{tag}" for tag in re.findall(r"optimaru-[^\"]*?-cp3(\d+)-cp3\d+-", lock_text)}
    accepted = SpecifierSet(plugin_project["requires-python"])
    assert wheels and {f"3.{minor}" for minor in range(8, 30) if accepted.contains(f"3.{minor}.0")} == wheels
    # The README states the Pythons and the count of use cases.
    readme = (plugin_root / "README.md").read_text()
    minors = sorted(int(wheel[2:]) for wheel in wheels)
    assert f"Python 3.{minors[0]} to 3.{minors[-1]}" in readme
    assert re.findall(r"(\d+) use cases", readme) == [str(USE_CASES)]
    # The directory holds each file of a plugin to a size; the lock is the large one.
    assert (plugin_root / "uv.lock").stat().st_size < 256 * 1024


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
    entry = PLUGINS["optimaru"]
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
