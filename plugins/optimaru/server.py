"""Starts optimaru's MCP server (stdio) for the Claude Code plugin.

The plugin runs this file with uv from the lockfile beside it, so the code that runs is the
pinned optimaru release and nothing else. The server itself is `optimaru.mcp` in the package.
uv starts it with the plugin folder as the working directory, not the user's: a tool that takes a
file path from the user must not resolve it against the working directory.
"""

from optimaru.mcp import main

if __name__ == "__main__":
    main()
