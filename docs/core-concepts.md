# Core concepts

Flowmatic keeps the graph model small: nodes, actions, flows, and a shared store.

## Node lifecycle

Every node runs three steps:

1. `prep(shared)` reads the shared store and returns a prep result.
2. `exec(prepRes)` performs compute. It should not read or write `shared`. Failures retry up to `maxRetries` times, waiting `wait` between attempts.
3. `post(shared, prepRes, execRes)` writes results and returns an action string. A `null` action is treated as `"default"`.

If every retry fails, `execFallback` runs. The default fallback rethrows the last error.

`maxRetries` must be at least 1. Construction throws `FlowConfigurationException` otherwise.

## Actions and successors

```kotlin
review - "approved" then payment
review - "needs_revision" then revise
revise then review
```

`then` is the default transition. `- "action" then next` registers a named successor. `Flow.run` starts at the start node, follows the action returned by `post`, and stops when the current node has no successor for that action.

`node.run(shared)` executes one node and does not follow successors.

## Shared store and params

The shared store is a `MutableMap<String, Any?>` owned by the caller. Each run should pass its own map.

Params are identifiers for batch work. `setParams` copies the input map. During a flow run, params live on the run context, so one tenant cannot observe another tenant's params on a shared compiled graph.

## Flows

A `Flow` is itself a node:

- `prep` / `post` still run.
- `exec` is replaced by orchestration of child nodes.
- `post` returns the last child action, so an outer flow can branch on an inner flow.

A flow with no start node throws `FlowConfigurationException("Flow has no start node")`.

## Batch

- `BatchNode.prep` returns an iterable. `exec` runs once per item. A `null` prep result is treated as empty.
- `BatchFlow.prep` returns a list of param maps. The inner graph runs once per map.

## Async

Coroutine equivalents:

- `AsyncNode`, `AsyncFlow`
- `AsyncBatchNode`, `AsyncParallelBatchNode`
- `AsyncBatchFlow`, `AsyncParallelBatchFlow`

`AsyncFlow` can run both async and regular nodes. Parallel batch items keep independent retry counters.

Call `runAsync`, not `run`, on async types.

## Guardrails

`RunLimits(timeout, maxSteps)` applies to the outermost run. Defaults are 30 seconds and 1,000 steps. Exceeding them throws `FlowTimeoutException` or `MaxStepsExceededException`.
