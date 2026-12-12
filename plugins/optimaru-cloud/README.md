# optimaru-cloud (hosted MCP server)

This plugin connects Claude Code to optimaru's hosted MCP server at
https://app.optimaru.com/api/mcp. With it, Claude can read the data of your optimaru products
(delivery routing, warehouse, rostering, field service and supply planning) and solve optimization
use cases on the optimaru API, for example "which orders are still unassigned today?" or "plan
tomorrow's routes for these stops". Nothing is installed or run on your machine.

## Setup

1. Create an API key (`om_live_…`) at https://developers.optimaru.com under API keys. Pick the
   organization account to read organization data.
2. Install the plugin and enter the key when asked (`/plugin configure optimaru-cloud@optimaru`
   changes it later), then restart Claude Code.

## Tools

`list_products`, `product_api_reference` and `product_read` read product data; `list_use_cases`,
`describe_use_case`, `solve` and `get_solve_job` solve optimization problems.

## What it sends

- Every tool call goes to https://app.optimaru.com/api/mcp with your key in the `X-API-Key`
  header. The server reads only what that key's account can read.
- Product reads only read: the server serves them from read-only routes and changes no data.
- `solve` sends the problem you give it to the optimaru API, where it is solved and kept as a job of
  your account like any API job, and counts as that account's API usage.

Documentation: https://optimaru.com/en/products/mcp/ · License: Apache-2.0 (the `LICENSE` file at
the root of this repository).
