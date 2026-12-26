# Using optimaru from an AI assistant

An AI assistant can solve problems with optimaru through the MCP server in the package, and read
this documentation as plain text. Both are optional.

In Claude Code, install the plugin. It needs [uv](https://docs.astral.sh/uv/) and Python 3.11 to 3.14:

```text
/plugin marketplace add optimaru/optimaru
/plugin install optimaru@optimaru
```

For another assistant, [add the server to its configuration](#configuring-an-mcp-client).

## The documentation as text: llms.txt

Two files in the [llms.txt](https://llmstxt.org/) format are built from these pages. Give an assistant
one of the addresses when it should answer from the documentation:

- <https://optimaru.com/engine-docs/llms.txt>: what optimaru is, and one link per page.
- <https://optimaru.com/engine-docs/llms-full.txt>: the text of the pages in one file, without the
  "Adding a constraint" guides and the changelog.

These are the newest release's. Each version has its own pair at its root, such as
`engine-docs/dev/llms.txt`.

## The MCP server

The [Model Context Protocol](https://modelcontextprotocol.io/) (MCP) is how an assistant calls tools
on your machine. The server is an optional extra of the package:

```bash
pip install "optimaru[mcp]"
python -m optimaru.mcp     # or: optimaru-mcp
```

It talks over stdio. You do not start it yourself: the assistant's MCP client starts and stops it.

### Tools

| Tool | What it does |
| --- | --- |
| `list_use_cases` | The 24 use cases, each with its family and what it decides. |
| `describe_use_case` | A use case's constraints, its Enterprise constraints and the JSON schema of the input `solve` takes. |
| `solve` | Solves that JSON and returns the solution with its score. Takes `time_limit_seconds` (10 by default), `random_seed` and `constraints`, a list of picks such as `[{"name": "travel_time_cost", "weight": 10}]` that replaces the default set. |
| `score_solution` | The hard and soft score of a solution, and per constraint its level, weight, raw cost and the number of units that have a cost. |
| `recommend` | The best places for one element (a visit, a shift, an item, by its id), each with its score and the constraints that change. `top` rows, 5 by default, at most 50. |
| `explain` | What each placed element costs, and which constraints keep each unplaced one out. `top` rows per list, 20 by default, at most 50, with the full counts. |

- Five use cases take a request instead of a problem: vehicle routing, pickup and delivery, order
  picking, employee scheduling and school timetabling. There `score_solution`, `recommend` and
  `explain` need the request beside the solution.
- For a school timetabling request with `weights`, give the same costs as `constraints`. Quickstart
  mode is not scored. A lesson is named `<course id or parallel group>#<k>`, as `explain` lists it.
- `recommend` and `explain` refuse semiconductor scheduling, whose values are priorities and not
  places.

### Limits

The tools write no files and keep nothing between calls.

- A solve gets at most `OPTIMARU_MCP_MAX_SECONDS` seconds, 60 by default. A longer limit is cut, and
  the answer says which one it ran with.
- A solve runs one search start and without `full_assert`, whatever the request asks for.
- `solve`, `recommend` and `explain` run one at a time; a second call waits. `explain` scores every
  element, which takes a while on a large solution.

### Where it solves

On your machine. With `OPTIMARU_API_KEY` in the server's environment, `solve` goes to the optimaru
API instead ([Solving on the optimaru API](use-cases/README.md#solving-on-the-optimaru-api)): the
problem leaves the machine, and the answer says `"solved_on": "optimaru API"`. The other tools always
run locally. Enterprise constraints are solved only on the API, by an account with the Enterprise
edition.

### Configuring an MCP client

Most clients read a JSON configuration of this shape. Your client's documentation says where the file
is and what its top-level key is called.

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

- `command` is the Python that has `optimaru[mcp]` installed. For a virtual environment, give the full
  path (`/path/to/venv/bin/python`, or `...\Scripts\python.exe` on Windows).
- With uv, nothing has to be installed first: `"command": "uvx"`,
  `"args": ["--from", "optimaru[mcp]", "optimaru-mcp"]`.
- To solve on the optimaru API, add `"OPTIMARU_API_KEY": "om_live_..."` to `env`.

To check the server outside a client, start it by hand: it waits silently for a client on stdin.

### Claude Code plugin

The plugin of the first section runs the optimaru release that its version pins. Update it with
`/plugin update optimaru@optimaru`.

Its one option is an optimaru API key (`/plugin configure optimaru@optimaru`). Leave it empty to solve
on your machine. An `OPTIMARU_API_KEY` in your shell does not reach the plugin's server.

A second plugin, `optimaru-cloud`, is for an optimaru account:

```text
/plugin install optimaru-cloud@optimaru
```

- It runs nothing on your machine. It connects to the hosted MCP server
  `https://app.optimaru.com/api/mcp` (Streamable HTTP) and sends your API key, which is required, with
  every request.
- The server reads your account's product data (delivery routing, warehouse, rostering, field service,
  supply planning), read-only, and solves on the API. Each solve counts as API usage.
- A key the server does not accept shows up in Claude Code as a failed connection.
- Other clients that speak Streamable HTTP can connect to the same address, with the key in an
  `X-API-Key` header.

[The product page](https://optimaru.com/en/products/mcp/) has the setup step by step.

### MCP Registry

The [MCP Registry](https://registry.modelcontextprotocol.io/) lists the server as
`io.github.optimaru/optimaru`. A client that installs servers from the registry starts it with uv.

### From Python

The tools are plain functions of `optimaru.mcp`, with the same arguments:

```python
from optimaru import mcp

mcp.list_use_cases()[0]["use_case"]                 # 'assembly_line_balancing'
schema = mcp.describe_use_case("knapsack")["input_schema"]
```

`optimaru.mcp.create_server()` returns the server object, to embed or test it.
