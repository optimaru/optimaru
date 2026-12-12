"""Starts optimaru's MCP server (stdio) for the Claude Code plugin.

The plugin runs this file with uv from the lockfile beside it, so the code that runs is the
pinned optimaru release and nothing else. The server itself is `optimaru.mcp` in the package.
uv starts it with the plugin folder as the working directory, not the user's: a tool that takes a
file path from the user must not resolve it against the working directory.

The plugin hands its api_key option over as CLAUDE_PLUGIN_OPTION_API_KEY, the name the plugin
directory accepts, and this file puts it where the package reads a key, before the package is
imported. It always overwrites OPTIMARU_API_KEY, empty when the option is, and drops
OPTIMARU_API_URL, so only the plugin's option decides where a solve goes: a key or an API address in
the user's shell never reaches the server.
"""

import os

os.environ["OPTIMARU_API_KEY"] = os.environ.pop("CLAUDE_PLUGIN_OPTION_API_KEY", "")
os.environ.pop("OPTIMARU_API_URL", None)

from optimaru.mcp import main  # noqa: E402  (after the environment is set)

if __name__ == "__main__":
    main()
