# Swift

Flowmatic ships a Swift package in [`swift/`](https://github.com/andylamgot/FlowMatic/tree/main/swift) for iOS, macOS, and Linux. On-device agents can run the same action-based graphs as the Kotlin runtime, with async/await and structured concurrency.

- Source: [https://github.com/andylamgot/FlowMatic](https://github.com/andylamgot/FlowMatic)
- Docs: [https://andylamgot.github.io/FlowMatic/](https://andylamgot.github.io/FlowMatic/)

## Install

Swift 6 or newer is required. The package supports iOS 16, macOS 13, and Linux, and has no third-party dependencies.

```bash
git clone https://github.com/andylamgot/FlowMatic.git
cd FlowMatic/swift
swift test
swift run Hello
```

Add the package to an app:

```swift
.package(path: "swift")
```

Then depend on the `Flowmatic` library product.

## Quick start

```swift
import Flowmatic

final class HelloNode: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["message"] = "hello from Flowmatic"
        return shared["message"]
    }
}

let shared = SharedStore()
try await Flow(start: HelloNode()).run(shared)
print(shared.string("message") ?? "")
```

## Semantics shared with Kotlin

- A node runs `prep`, `exec`, and `post`. `post` returns an action. A missing successor ends the run.
- `maxRetries` is the total number of `exec` attempts. `wait` pauses between failures. `execFallback` runs after the last failure.
- Params and retry counters live on the run, so concurrent tenants can share one compiled graph. `node.run` copies params into that run, then writes the mutated params back, matching Kotlin `Node.run`.
- `WorkflowCompiler` reads `start_node_id`, `nodes`, and `edges`. A `null` target ends the run. Missing start nodes, dangling edges, and unknown types throw `WorkflowCompileError`. Numeric ids keep the JSON primitive text, matching Kotlin. Whole-number scientific notation such as `1e2` is accepted for limits. Fractional limits and `max_steps` values outside the 32-bit Int range are ignored. `edges: null` is rejected.
- `RunLimits` defaults to a 30 second timeout and 1,000 steps.

## Swift differences

- Every node method is `async throws`. There is no separate `AsyncNode` or `AsyncFlow`.
- `SharedStore` is a lock-protected class rather than a raw dictionary. Independent key writes are atomic. Read-modify-write of one key must use `withLock`.
- Concurrent tenants should call `flow.run(shared, params:)` instead of `setParams` then `run`.
- `ParallelBatchFlow` gives each batch its own params table and retry counter. After the batches finish, `post` sees the params sequential `BatchFlow` would leave on each visited node, including nested flows and branches the last batch did not visit.
- `BatchNode` and `ParallelBatchNode` return `BatchResults`. A `nil` item `exec` stays `nil`, matching Kotlin.
- A nested `node.run` outside a `Flow` uses that node's local params. Inside a `Flow`, it uses the run params table.
- Open node classes use `@unchecked Sendable`. Mutable graph wiring is stored behind locks.
- `then` registers the default edge. `on("action", next)` registers a named edge.
- Batch `prep` can return `BatchList`, `[String]`, `[Int]`, `[Params]`, `Set<String>`, or `Set<Int>`.
- `NodeSpec.string` returns the JSON primitive text. `NodeSpec.int` parses that text as an integer, so `1.0` is not an int and `"3"` is `3`.

## Examples

| Command | What it shows |
| --- | --- |
| `swift run Hello` | A single node inside a `Flow` |
| `swift run Branching` | Action edges and a retry loop |
| `swift run BatchMapReduce` | `BatchNode` map plus a reduce node |
| `swift run JsonWorkflow` | JSON compiler with cloud/local fallback |
| `swift run OnDeviceAgent` | Pluggable `LLMClient` running on device |

The on-device example uses `LLMNode` with a local `LLMClient`. Swap in a client that calls Apple Foundation Models, Core ML, or a remote API.

## API

| Type | Role |
| --- | --- |
| `Node` | Retries, `wait`, `execFallback`, `curRetry` |
| `BatchNode` | Sequential per-item `exec` |
| `ParallelBatchNode` | Parallel per-item `exec` with isolated retries |
| `Flow` | Action orchestration and nested flows |
| `BatchFlow` | Replay the inner graph per param map |
| `ParallelBatchFlow` | Parallel batch replay |
| `NodeRegistry` / `WorkflowCompiler` | JSON graph compiler |
| `LLMClient` / `LLMNode` | Pluggable language-model node |
