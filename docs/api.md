# API reference

Package: `io.flowmatic`

## Nodes

| Type | Role |
| --- | --- |
| `BaseNode` | Params, successors, `prep` / `exec` / `post`, `run` |
| `Node` | Retries, `wait`, `execFallback`, `curRetry` |
| `BatchNode` | Per-item `exec`; `null` prep is empty |
| `AsyncNode` | `prepAsync` / `execAsync` / `postAsync` / `runAsync` |
| `AsyncBatchNode` | Sequential async batch |
| `AsyncParallelBatchNode` | Parallel async batch with per-item retries |

Useful members:

- `setParams(params)` copies the map
- `next(node, action = "default")`
- `then` infix for the default edge
- `- "action" then node` for a named edge

## Flows

| Type | Role |
| --- | --- |
| `Flow` | Sync orchestration, `run(shared)` |
| `BatchFlow` | Replay the inner graph per param map |
| `AsyncFlow` | Coroutine orchestration, `runAsync(shared)` |
| `AsyncBatchFlow` | Sequential async batch flow |
| `AsyncParallelBatchFlow` | Parallel async batch flow |

`Flow` and `AsyncFlow` accept `RunLimits`. Nested flows inherit the outer run's limits.

## Workflow compiler

Package: `io.flowmatic.workflow`

- `NodeRegistry.register(type, factory)`
- `WorkflowCompiler.compile(json)` returns `CompiledWorkflow`
- `CompiledWorkflow.flow` is an `AsyncFlow`
- `jsonObjectToShared` / `sharedToJsonObject` convert HTTP payloads

## Errors

| Type | When |
| --- | --- |
| `FlowConfigurationException` | `maxRetries < 1`, missing start node, async `run()` misuse |
| `WorkflowCompileException` | Invalid JSON graph |
| `FlowTimeoutException` | Run exceeded `timeout` |
| `MaxStepsExceededException` | Run exceeded `maxSteps` |

## Gradle modules

| Module | Purpose |
| --- | --- |
| `:core` | Multiplatform library, JVM + JS |
| `:examples` | Compiling Kotlin examples and tests |
| `:cookbook` | Product-pattern cookbook examples and tests |
| `:worker` | Cloudflare Worker entrypoint |
