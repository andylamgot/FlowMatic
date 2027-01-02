# Flowmatic

Flowmatic is a small Kotlin runtime for action-based workflows. A node reads a shared store, runs compute, writes results, and returns an action. A flow follows those actions until an edge ends the run.

The same core compiles to the JVM for tests and services, and to JavaScript for Cloudflare Workers. A separate SmartC runtime in `smartc/` runs a fixed-size graph as a Signum smart contract.

- Source: [https://github.com/andylamgot/FlowMatic](https://github.com/andylamgot/FlowMatic)
- Docs in this repository: [docs/](https://github.com/andylamgot/FlowMatic/tree/main/docs)

GitHub Pages is not enabled on the repository. The previously advertised Pages URL returned HTTP 404 on 2027-01-02.

![Flowmatic architecture](assets/architecture.svg)

## Install

Clone the repository and build with the Gradle wrapper. JDK 17 or newer is required.

```bash
git clone https://github.com/andylamgot/FlowMatic.git
cd FlowMatic
./gradlew :core:jvmTest :examples:jvmTest :cookbook:jvmTest
```

Depend on the `core` module from the other Gradle modules in this repository (`examples`, `cookbook`, and `worker`).

## Quick start

```kotlin
import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore

class HelloNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["message"] = "hello from Flowmatic"
        return null
    }
}

fun main() {
    val shared = mutableMapOf<String, Any?>()
    Flow(HelloNode()).run(shared)
    println(shared["message"])
}
```

Compile and run the hello example:

```bash
./gradlew :examples:runHello
./gradlew :cookbook:runHello
```

## Design principles

1. **Nodes stay small.** `prep` reads, `exec` computes, `post` writes and returns the next action.
2. **Flows are graphs.** Successors are keyed by action. A missing successor ends the run.
3. **JSON graphs compile at runtime.** Node types resolve through a registry; the process does not need a rebuild to load a new definition.
4. **Runs are isolated.** Params and retry counters live on the run, so concurrent tenants can share one compiled flow.
5. **Guardrails are on by default.** Each run has a timeout and a max-steps limit so cyclic graphs cannot run away.

## Cookbook

Built with Flowmatic: real product patterns. See [Cookbook](cookbook.md).
