# Using optimaru from an AI assistant

An AI assistant can read optimaru's documentation in a form made for language models, and it can
solve with optimaru through an MCP server that the package ships. Both are optional; neither
changes how the package solves.

## The documentation as text: llms.txt

Every version of this site carries two plain-text files in the [llms.txt](https://llmstxt.org/)
format, written from the same pages as the site on every build:

- `llms.txt`: what optimaru is, then one link per page with its first sentence. The per-use-case
  "Adding a constraint" guides and the changelog are under "Optional".
- `llms-full.txt`: the text of every page outside "Optional" (the home page, how a solve runs, the
  extending guides, the use-case overview and every use case's guide, Python and C++ pages) in one
  file, its links made absolute.

They sit at the root of each version built since they were added (`dev/llms.txt`, and every
release from the one after 0.13), and the site's root holds the newest release's pair, or dev's
while no release has them: <https://optimaru.github.io/optimaru/llms.txt> and
<https://optimaru.github.io/optimaru/llms-full.txt>. Give an assistant one of these addresses when
it should answer from the documentation rather than from what it remembers.

## The MCP server

The [Model Context Protocol](https://modelcontextprotocol.io/) (MCP) is how an assistant calls
tools on your machine. optimaru's server is an optional extra, built on the official MCP Python
SDK:

```bash
pip install "optimaru[mcp]"
python -m optimaru.mcp     # or: optimaru-mcp
```

It talks over stdio, so you do not start it yourself: the assistant's MCP client starts it as a
subprocess and stops it when it is done.

### Tools

| Tool | What it does |
| --- | --- |
| `list_use_cases` | The 24 use cases, each with its family and what it decides. |
| `describe_use_case` | A use case's constraints (name, default level and weight, whether it is on by default, label, description), its Enterprise constraints with their parameters (picked like the others, solved only on the optimaru API by an account with the Enterprise edition; a local solve refuses them) and the JSON schema of the input `solve` takes: a problem model for most use cases, a request for vehicle routing, pickup and delivery, order picking, employee scheduling and school timetabling. |
| `solve` | Solves that JSON and returns the solution's JSON (with its score). Takes `time_limit_seconds` (10 by default), `random_seed` and `constraints`, a list of picks such as `[{"name": "travel_time_cost", "weight": 10}]` that replaces the default set. |
| `score_solution` | Scores a solution without solving: the engine's hard and soft score and, per constraint, its level, weight, total raw cost and the number of units (vehicles, shifts, ...) that have a cost. For a request use case it takes the request beside the solution; an employee scheduling request is scored with its own `constraints`, and a school timetabling request with `weights` needs the same costs as `constraints` (quickstart mode is not scored). |
| `recommend` | The best places for one element of a solution (a visit, a shift, an item, named by its id), best first: where (vehicle and positions, or the value), the score there, the score change, and every constraint whose total changes with its total before and after. `top` rows, 5 by default and at most 50. It takes the solution and request as `score_solution` does; nothing is solved or changed. A school timetabling lesson is named `<course id or parallel group>#<k>`, as `explain` lists it. Semiconductor scheduling is refused: its values are decode priorities, not places. |
| `explain` | What each placed element of a solution costs and what keeps each unplaced one out: per placed element, the score with it taken out (routes and sequences) or moved to its best other value (assignments), best change first; per unplaced one, its best place and the constraints that block it, hard first. Each list is cut to `top` rows (20 by default, at most 50), with the full counts. Semiconductor scheduling is refused. |

A typical conversation: the assistant lists the use cases, picks one, reads its schema, builds a
problem from what you told it, solves, explains the score from `score_solution`, then changes a
constraint's weight or level and solves again. Asked "why is this visit unassigned?" or "where else
could this shift go?", it calls `explain` or `recommend` on the solution it holds instead of solving
again.

### Limits

The tools read and compute; none writes a file or keeps anything between calls. A solve is
bounded:

- Its time limit is at most `OPTIMARU_MCP_MAX_SECONDS` seconds, 60 unless the server's environment
  says otherwise; a longer one asked for is cut to it, and the answer says which limit it ran with.
- It runs one search start, whatever a request asks for, and a request's `full_assert` (a slow
  debugging check) is turned off.
- Solves run one at a time: a second call waits until the first is done. `recommend` and
  `explain` share that queue: they do not solve, but `explain` scores every element of the
  solution, which on a large one takes a while.

### Where it solves

On the machine that runs the server, unless the server's environment has `OPTIMARU_API_KEY`: then
`solve` goes to the optimaru API exactly as `solve` and `solve_request` do in Python
([Solving on the optimaru API](use-cases/README.md#solving-on-the-optimaru-api)), and its answer
says `"solved_on": "optimaru API"`. The problem then leaves the machine. `score_solution`,
`recommend`, `explain`, `describe_use_case` and `list_use_cases` always run locally.

### Configuring an MCP client

Most MCP clients (desktop assistants, coding assistants, editor extensions) read a JSON
configuration with one entry per server: the command to start it, its arguments and its
environment. The entry for optimaru, in the shape most clients use:

```json
{
  "mcpServers": {
    "optimaru": {
      "command": "python",
      "args": ["-m", "optimaru.mcp"],
      "env": {"OPTIMARU_MCP_MAX_SECONDS": "30"}
    }
  }
}
```

- `command` must be the Python that has `optimaru[mcp]` installed. With a virtual environment,
  give its interpreter's full path (`/path/to/venv/bin/python`, or `...\Scripts\python.exe` on
  Windows), or use the `optimaru-mcp` script from that environment as the command, with no
  arguments.
- With [uv](https://docs.astral.sh/uv/), a client can start the server without an installed
  environment: `"command": "uvx"`, `"args": ["--from", "optimaru[mcp]", "optimaru-mcp"]`.
- To solve on the optimaru API, add `"OPTIMARU_API_KEY": "om_live_..."` to `env`. Leave it out to
  solve locally.
- Clients that add servers from a command line take the same three parts: a name (`optimaru`),
  the command and its arguments, and the environment variables.

Where the configuration file lives and what the top-level key is called differ between clients;
their documentation says. To check the server outside a client, run it under the MCP project's
inspector, or start it by hand: it waits silently for a client on stdin.

### Claude Code plugin

This repository is also a Claude Code plugin marketplace. Its `optimaru` plugin starts the server
with [uv](https://docs.astral.sh/uv/) from a lockfile in the plugin, so uv and Python 3.11 to 3.14 must
be installed and nothing else. It runs the optimaru release that plugin version pins; update the plugin
(`/plugin update optimaru@optimaru`) to move to a newer one:

```text
/plugin marketplace add optimaru/optimaru
/plugin install optimaru@optimaru
```

The plugin has one option, the optimaru API key (`/plugin configure optimaru@optimaru`). Leave it
empty to solve on your machine. With a key, `solve` runs on the optimaru API, which is also where
Enterprise constraints are solved; the plugin gives the server that key and no other, so an
`OPTIMARU_API_KEY` in your shell does not reach it.

The same marketplace has a second plugin, `optimaru-cloud`, for an optimaru account. It runs nothing
on your machine: it connects Claude Code to the hosted MCP server of the optimaru API
(`https://app.optimaru.com/api/mcp`, Streamable HTTP) and sends your API key with every request.
That server reads your account's product data (delivery routing, warehouse, rostering, field service,
supply planning; read-only, only what the account may read) and solves use cases on the API, where
each solve counts as API usage of the account:

```text
/plugin install optimaru-cloud@optimaru
```

Its one option, the API key, is required. A key the server does not accept shows up in Claude Code as
a failed connection (the client then tries to sign in another way, which the server does not offer).
Other clients that speak Streamable HTTP can connect to the same address with the key in an
`X-API-Key` header. What each product lets the assistant read, and the setup step by step, are on
[the product page](https://optimaru.com/en/products/mcp/).

### MCP Registry

The server is listed in the [MCP Registry](https://registry.modelcontextprotocol.io/) as
`io.github.optimaru/optimaru`, from 0.18.1 on. A client that installs servers
from the registry finds it under that name and starts it with uv, as above; the entry names the
two environment variables, `OPTIMARU_API_KEY` and `OPTIMARU_MCP_MAX_SECONDS`.

### From Python

The tool functions are plain functions of `optimaru.mcp` as well, with the same arguments:

```python
from optimaru import mcp

mcp.list_use_cases()[0]["use_case"]                 # 'assembly_line_balancing'
schema = mcp.describe_use_case("knapsack")["input_schema"]
```

`optimaru.mcp.create_server()` returns the server object, for embedding it or testing it with the
SDK's in-process client.
