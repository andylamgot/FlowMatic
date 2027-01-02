# C

Flowmatic has a portable C11 library in `c/` for servers, desktops, mobile, and embedded devices. The AI agents and workflow graphs run off-chain in this library. It is standard C, not the Signum SmartC dialect.

- Source: [https://github.com/andylamgot/FlowMatic](https://github.com/andylamgot/FlowMatic)
- Docs: [https://andylamgot.github.io/FlowMatic/](https://andylamgot.github.io/FlowMatic/)

## Build

CMake 3.16 or newer is required. The library has no third-party dependencies.

```bash
cmake -S c -B c/build -DFLOWMATIC_WITH_THREADS=ON
cmake --build c/build
./c/build/flowmatic_tests
./c/build/flowmatic_hello
```

CMake builds both `libflowmatic.a` and `libflowmatic.so` (or the platform equivalent). Public headers live in `c/include/flowmatic/flowmatic.h`.

| Option | Default | Meaning |
| --- | --- | --- |
| `FLOWMATIC_WITH_THREADS` | `ON` | Parallel batch nodes and flows use pthreads, or Win32 threads on Windows |
| `FLOWMATIC_C99` | `OFF` | Compile the unthreaded library as C99 |
| `FLOWMATIC_SANITIZE` | empty | Pass `address,undefined` or `thread`. ThreadSanitizer needs a compiler runtime; Homebrew GCC on macOS does not provide one |
| `FLOWMATIC_WITH_SIGNAAI` | `OFF` | Optional SignaAI stamp and escrow nodes. See [SignaAI (C)](signaai-c.md) |

The unthreaded build keeps a single-threaded core for embedded targets. Parallel batch APIs still exist; they run sequentially and keep per-item retry counters.

## ABI

The ABI uses opaque handles, explicit create/destroy, status codes plus `fm_error` messages, and optional allocator hooks:

```c
fm_allocator alloc = { ctx, my_malloc, my_realloc, my_free };
fm_runtime_init(&alloc, &err);
```

Node behaviour is a set of function pointers plus a `user` pointer:

```c
fm_node_ops ops = { prep, exec, post, fallback };
fm_node *node = fm_node_create(&ops, user, 3, 50, &err);
```

`prep` reads the shared store. `exec` computes and may fail. After `max_retries` failed attempts, `fallback` runs. `post` writes results and fills an action buffer. An empty action is treated as `"default"`. A missing successor ends the run.

`fm_node_run` executes one node. `fm_flow_run` follows successors. Nested flows inherit the outer run.

## Shared action codes

These numeric codes match the other Flowmatic runtimes. JSON workflows still use the action names.

| Name | Code |
| --- | --- |
| `default` | 0 |
| `SUCCESS` | 1 |
| `FAIL` | 2 |
| `APPROVED` | 3 |
| `REJECTED` | 4 |
| `RETRY` | 5 |

A JSON edge whose `target` is `null` ends the run, the same as target `0` in the numeric tables.

## JSON compiler

```c
fm_registry *registry = fm_registry_create(&err);
fm_registry_register(registry, "CloudLLM", cloud_factory, NULL, &err);
fm_compiled *compiled = fm_compile(registry, json, NULL, &err);
fm_flow_run(fm_compiled_flow(compiled), shared, NULL, 0, &err);
```

The schema is the same `start_node_id` / `nodes` / `edges` document described in [JSON workflow schema](json-workflow.md). Compilation fails when the start node is missing, an edge dangles, or a type is not registered.

A factory receives the node spec as an `fm_value` map, so extra fields such as `model` are available. An LLM node can call HTTP through a user callback (`fm_http_fn`) rather than linking a client into the library.

## Isolation and guardrails

Params and retry counters live on the run. One compiled graph can serve concurrent tenants when each run has its own shared store.

Defaults: timeout 30 seconds on a monotonic clock, `max_steps` 1000, allocation cap 64 MiB, JSON cap 1 MiB. Exceeding timeout, steps, or memory limits returns `FM_ERR_TIMEOUT`, `FM_ERR_MAX_STEPS`, or `FM_ERR_LIMIT`.

A blocking `exec` callback cannot be preempted. The timeout is checked between steps and retry attempts.

## Examples

| Program | What it shows |
| --- | --- |
| `flowmatic_hello` | One node inside a flow |
| `flowmatic_branching` | Pass path and a fail/retry loop |
| `flowmatic_json_workflow` | JSON compiler with a CloudLLM stub, local fallback, and an HTTP callback |

## Semantic notes versus Kotlin

- One C API covers the sync runtime. Parallel batches use threads when `FLOWMATIC_WITH_THREADS` is on.
- Errors are status codes, not exceptions.
- Timeout uses a monotonic clock. Kotlin JVM uses wall-clock milliseconds.
- Memory and JSON size limits are extra C guardrails.
- A failed parallel item waits for sibling callbacks to return; C cannot cancel a running callback.
- Parallel batch flows keep a separate params table per item so concurrent batches do not overwrite each other. Kotlin `AsyncParallelBatchFlow` still shares one params table on the run.
