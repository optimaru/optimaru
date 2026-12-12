"""Starts optimaru's MCP server (stdio) for the Claude Code plugin.

The plugin runs this file with uv from the lockfile beside it, so the code that runs is the
pinned optimaru release and nothing else. The server itself is `optimaru.mcp` in the package.
"""

from optimaru.mcp import main

if __name__ == "__main__":
    main()
