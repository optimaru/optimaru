# Solving on the optimaru API

The optimaru API runs the Enterprise edition of the engine as a hosted service. A program moves onto it with one setting, an API key:

```bash
export OPTIMARU_API_KEY=om_live_...
```

```python
import optimaru

optimaru.use_api("om_live_...")   # the same in code; without an argument it reads OPTIMARU_API_KEY
optimaru.use_local()              # solve on this machine again
```

`solve(model, ...)` and `solve_request(request, ...)` then send the problem to the API, wait for the job and return what they return here. Without a key nothing is sent.

**What is sent, and where**

- The problem and the settings go over https to `https://app.optimaru.com`, or to the address in `OPTIMARU_API_URL` or `use_api(key, url=...)` (http only for localhost). Redirects are not followed.
- Only `solve` and `solve_request` go to the API. `calculate_score`, `constraint_costs`, `Solver(config).solve(...)` and the other helpers run on this machine.
- `use_api()` applies to the process that calls it. Worker processes that start fresh (spawn, forkserver) need their own call or the environment variable.

**What is refused** instead of being solved here without notice

- a compiled problem: pass its model (`Model.from_core(problem)`), or, in the five use cases with their own request, the problem model or a request
- a callback (`on_new_best`, employee scheduling's `select`), a move library (`config.custom_moves.libraries`) and a non-finite number
- a setting or a field that the API's released engine does not know, by its name

**Results**

- The same seed, step limit and engine version give the same result there as here. Settings you leave at their default take the default of the API's engine.
- A dict in the result has the same entries, possibly in another order. Read it by key.

**Errors and waiting**

- A refusal or a failure raises `optimaru.ApiError` with `status`, `code` (`"INVALID_CREDENTIALS"`, `"PLAN_LIMIT_EXCEEDED"`, `"VALIDATION_ERROR"`, `"JOB_FAILED"`, ...), `detail` and `retry_after`. The plan of the key limits how long a job may run and how many starts it may take.
- The call waits at most twice the time limit (times the parallel starts, for a request) plus ten minutes. Then it cancels the job and raises `"JOB_TIMEOUT"`. Ctrl-C cancels the job too.
- Reading the state of a job is tried again after a network error, a 5xx, a 408 or a 429. Creating one is not, since that could solve it twice.
