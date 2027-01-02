<p align="center">
  <img src="assets/banner.svg" alt="Flowmatic: nodes, actions, flows, and guardrails" width="100%" />
</p>

<p align="center">
  <a href="https://github.com/andylamgot/FlowMatic/actions/workflows/ci.yml"><img src="https://github.com/andylamgot/FlowMatic/actions/workflows/ci.yml/badge.svg" alt="CI" /></a>
  <a href="docs/index.md"><img src="https://img.shields.io/badge/docs-source-0f766e" alt="Docs source" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-0e7490" alt="MIT license" /></a>
</p>

# Flowmatic

Flowmatic is a small multi-language runtime for AI agent workflows. A node reads a shared store, runs compute, writes results, and returns an action. A flow follows those action-labelled edges until a missing successor ends the run.

The Kotlin core on `main` compiles to the JVM and to JavaScript for Cloudflare Workers. JSON graphs compile at runtime. Timeout and max-steps limits are on by default.

[Docs source](docs/index.md) · [Cookbook](cookbook/) · [Worker](worker/) · [SmartC](smartc/) · [Contributing](CONTRIBUTING.md)

GitHub Pages is not enabled on this repository (`has_pages: false`). `https://andylamgot.github.io/FlowMatic/` returned HTTP 404 on 2027-01-02. Use the Markdown under [`docs/`](docs/) until Pages is turned on.

## Why Flowmatic

- **Nodes stay small.** `prep` reads, `exec` computes, `post` writes and returns the next action.
- **Flows are graphs.** Successors are keyed by action. Cycles stop at the run limits.
- **JSON graphs compile at runtime.** A registry maps node types; the process does not need a rebuild to load a new definition.
- **Runs are isolated.** Params and retry counters live on the run, so concurrent tenants can share one compiled flow.
- **Guardrails are on by default.** `RunLimits` defaults to 30 seconds and 1,000 steps.

<p align="center">
  <img src="assets/architecture.svg" alt="Flowmatic architecture: prep, exec, post, flow, Kotlin core, per-run isolation, optional on-chain SmartC" width="100%" />
</p>

## Measured on this tree

Numbers below were measured on 2027-01-02 from this repository. They describe size and tests. They are not a speed ranking.

| Measure | Value | How |
| --- | --- | --- |
| Kotlin core source | 19 files, 982 physical lines, 780 non-comment lines | `core/src/{commonMain,jvmMain,jsMain}` |
| Kotlin `commonMain` | 17 files, 860 physical lines, 683 non-comment lines | `core/src/commonMain` |
| Core direct dependencies | 2 | `kotlinx-coroutines-core` 1.10.2, `kotlinx-serialization-json` 1.9.0 |
| JVM core jar | 100,353 bytes | `core/build/libs/core-jvm-0.1.0.jar` |
| Worker Wrangler dry-run | 851.67 KiB upload, 147.91 KiB gzip | `npx wrangler deploy --dry-run` |
| Core tests | 19 JVM + 19 JS | `./gradlew :core:jvmTest :core:jsNodeTest` |
| Example tests | 5 | `./gradlew :examples:jvmTest` |
| Cookbook tests | 9 | `./gradlew :cookbook:jvmTest` |
| SmartC runtime | 577 physical lines, 523 non-comment lines | `smartc/src/flowmatic.smart.c` |
| SmartC tests | 10 | `cd smartc && npm test` |

Default run limits: 30 seconds, 1,000 steps (`RunLimits`).

## Quick start

JDK 17+ is required.

```bash
git clone https://github.com/andylamgot/FlowMatic.git
cd FlowMatic
./gradlew :core:jvmTest :examples:jvmTest :cookbook:jvmTest
./gradlew :examples:runHello
```

### Kotlin (on `main`)

```kotlin
class HelloNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["message"] = "hello from Flowmatic"
        return null
    }
}
fun main() {
    val shared = mutableMapOf<String, Any?>()
    Flow(HelloNode()).run(shared)
}
```

### Other languages

| Language | Status on `main` | Where |
| --- | --- | --- |
| Kotlin / JVM + JS | Present | [`core/`](core/), [`examples/`](examples/), [`cookbook/`](cookbook/), [`worker/`](worker/) |
| Signum SmartC | Present | [`smartc/`](smartc/) |
| C11 | In review | [PR #7](https://github.com/andylamgot/FlowMatic/pull/7) |
| Swift | In review | [PR #5](https://github.com/andylamgot/FlowMatic/pull/5) |
| C# / .NET | In review | [PR #4](https://github.com/andylamgot/FlowMatic/pull/4) |
| Solidity / EVM | In review | [PR #6](https://github.com/andylamgot/FlowMatic/pull/6) |

C, Swift, C#, and Solidity trees are not on `main`. This README does not invent APIs for those runtimes.

SmartC on `main`:

```bash
cd smartc
npm ci
npm run compile
npm test
```

## Comparison

Direct dependency counts for the Python packages come from PyPI `requires_dist` without extras, fetched 2027-01-02. Those libraries ship more batteries (providers, CLIs, tracing). Flowmatic ships a graph runtime.

| Runtime | Version measured | Direct deps | Notes |
| --- | --- | --- | --- |
| Flowmatic core | 0.1.0 | 2 | Graph, retries, JSON compiler, run limits |
| LangGraph | 1.3.6 | 6 | Python graph library |
| LangChain | 1.7.1 | 3 | Pulls `langchain-core` (12 direct) and LangGraph |
| LangChain Core | 1.9.8 | 12 | Shared LangChain primitives |
| CrewAI | 1.15.56 | 18 | Multi-agent framework |
| AutoGen AgentChat | 0.7.5 | 1 | Depends on `autogen-core` (6 direct) |
| smolagents | 1.26.2 | 6 | Agent library |

## Design patterns

| Pattern | Flowmatic piece |
| --- | --- |
| Single step | `Node` + `Flow` |
| Branch | `node - "action" then next` |
| Retry / fallback | `maxRetries`, `execFallback` |
| Map-reduce | `BatchNode` then a reduce `Node` |
| Agent loop | Action edges back to a decide node |
| Human approval | A node that waits on an approver, then branches |
| JSON graph | `WorkflowCompiler` + `NodeRegistry` |
| Isolation | Per-run params and retry counters |
| Cost guardrails | `RunLimits(timeout, maxSteps)` |

## Built with Flowmatic: real product patterns

The cookbook keeps the hello flow and five product-shaped examples. Each folder has a README, a Mermaid diagram, an offline mock LLM, and an optional OpenAI-compatible provider via `OPENAI_API_KEY`.

| Example | Pattern | Product source |
| --- | --- | --- |
| [hello](cookbook/hello/) | Single node | Flowmatic starter |
| [reverse-prompt](cookbook/reverse-prompt/) | Intent, reconstruct prompt + skill, self-review, retry/fallback | [andylamgot/reverseprompt](https://github.com/andylamgot/reverseprompt) · [reverseprompt.app](https://reverseprompt.app) |
| [reverse-courses](cookbook/reverse-courses/) | Map-reduce files into modules, lessons, quiz | No public reverseCourses / codebase2course repo found; pattern demo only |
| [foreword](cookbook/foreword/) | JSON-compiled planner / builder / reviewer | No public Foreword repo found; predecessor [SIGDAO/ihost](https://github.com/SIGDAO/ihost) |
| [reverse-mind](cookbook/reverse-mind/) | Agent with mock public-signal tools | [andylamgot/reverse-mind](https://github.com/andylamgot/reverse-mind) |
| [sigdao-reward](cookbook/sigdao-reward/) | Verify task, human approval, mock SIGDAO payout | [SIGDAO/Bettermi](https://github.com/SIGDAO/Bettermi) · [ihashing.hk](https://ihashing.hk) · [SIGDAO/sigdao-web3Store](https://github.com/SIGDAO/sigdao-web3Store) |

```bash
./gradlew :cookbook:jvmTest
./gradlew :cookbook:runReversePrompt
```

Search of `andylamgot`, `SIGDAO`, and `IHASHING-ACADEMY` on 2027-01-02 found no Foreword or reverseCourses repository. Those two examples follow the requested pattern only.

## Multi-tenant runs and cost guardrails

Pass a fresh shared map into each run. Params set with `setParams` are copied onto the run context, so one tenant cannot read another tenant's params on a shared compiled graph.

Every outermost run uses `RunLimits`. Exceeding the timeout throws `FlowTimeoutException`. Exceeding the step cap throws `MaxStepsExceededException`. Nested flows inherit the outer limits.

## Cloudflare Worker

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

The Worker exposes `GET /health` and `POST /v1/run`. Set `OPENAI_API_KEY` with Wrangler secrets. Do not commit keys. Details: [docs/cloudflare.md](docs/cloudflare.md).

## Optional on-chain runtime

[`smartc/`](smartc/) runs a fixed-size Flowmatic graph as a Signum smart contract. Compile and simulate locally. This repository does not deploy to a network. Details: [docs/smartc.md](docs/smartc.md).

`onchain/` and SignaAI are not on `main`. [PR #6](https://github.com/andylamgot/FlowMatic/pull/6) proposes grouping on-chain runtimes under `onchain/`.

## Build with AI agents

Read [AGENTS.md](AGENTS.md) before changing the runtime or cookbook. Keep nodes small, keep mock LLMs deterministic, and do not invent product features.

## Documentation

- [Home](docs/index.md)
- [Core concepts](docs/core-concepts.md)
- [JSON workflow schema](docs/json-workflow.md)
- [Cookbook](docs/cookbook.md)
- [Deploying on Cloudflare](docs/cloudflare.md)
- [Smart contracts (Signum SmartC)](docs/smartc.md)
- [API reference](docs/api.md)

## Star

If Flowmatic is useful, star [andylamgot/FlowMatic](https://github.com/andylamgot/FlowMatic).

## License

MIT. See [LICENSE](LICENSE).
