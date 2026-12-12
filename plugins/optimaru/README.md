# optimaru (local engine)

This plugin gives Claude Code the MCP server of the optimaru engine, an open-source optimization
engine for routing, scheduling, rostering and packing problems (24 use cases). Ask Claude to solve a
problem in plain words; it picks the use case, writes the input, solves it, and explains the result.

## Tools

- `list_use_cases`, `describe_use_case`: what the engine solves and the input each use case takes.
- `solve`: solves a problem and returns the solution and its score.
- `score_solution`, `recommend`, `explain`: score a given solution, suggest where to place an item,
  and explain why items were placed or left out.

## What it runs, sends and fetches

- It runs `server.py` in this folder with `uv run --frozen`, from the committed `uv.lock`: the code
  that runs is the pinned optimaru release on PyPI and its locked dependencies, nothing else. uv
  downloads those wheels from PyPI the first time. You need uv and Python 3.11 to 3.14.
- Without an API key (the default) every solve runs on your machine and nothing leaves it.
- With an API key (the optional `api_key` option, an `om_live_` key from
  https://developers.optimaru.com), `solve` sends the problem to the optimaru API at
  https://app.optimaru.com and counts as that account's API usage. That is also where Enterprise
  constraints are solved. The other tools always run locally.
- The server's tools read and write no files on your machine and keep no data.

Documentation: https://optimaru.github.io/optimaru/latest/ai-assistants/ · License: Apache-2.0
(the `LICENSE` file at the root of this repository).
