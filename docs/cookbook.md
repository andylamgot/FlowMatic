# Cookbook

Built with Flowmatic: real product patterns.

Each example lives in its own folder under [`cookbook/`](https://github.com/andylamgot/FlowMatic/tree/main/cookbook). Offline runs use a deterministic mock LLM. Set `OPENAI_API_KEY` to call an OpenAI-compatible endpoint.

| Example | Pattern | Product |
| --- | --- | --- |
| [hello](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/hello) | Single node flow | Flowmatic starter |
| [reverse-prompt](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/reverse-prompt) | Workflow, retry, fallback, self-review | [Reverse Prompt](https://github.com/andylamgot/reverseprompt) |
| [reverse-courses](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/reverse-courses) | Map-reduce | Pattern demo; no public reverseCourses repo found |
| [foreword](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/foreword) | JSON-compiled multi-agent | Pattern demo; public predecessor [iHost](https://github.com/SIGDAO/ihost) |
| [reverse-mind](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/reverse-mind) | Agent with tools | [ReverseMind](https://github.com/andylamgot/reverse-mind) |
| [sigdao-reward](https://github.com/andylamgot/FlowMatic/tree/main/cookbook/sigdao-reward) | HITL then mock payout | [Bettermi](https://github.com/SIGDAO/Bettermi), [iHashing](https://ihashing.hk) |

```bash
./gradlew :cookbook:jvmTest
./gradlew :cookbook:runHello
./gradlew :cookbook:runReversePrompt
./gradlew :cookbook:runReverseCourses
./gradlew :cookbook:runForeword
./gradlew :cookbook:runReverseMind
./gradlew :cookbook:runSigdaoReward
```

## Reverse Prompt

The public Reverse Prompt app analyses a GitHub repository or website and returns a reconstructed prompt and skill. The cookbook flow takes a code snippet, infers intent, reconstructs those two sections, then self-reviews. Reconstruct retries, then falls back.

## reverseCourses

No public reverseCourses or codebase2course repository was found under `andylamgot`, `SIGDAO`, or `IHASHING-ACADEMY`. The example maps each sample file to a lesson, then reduces the lessons into modules and a quiz.

## Foreword

No public Foreword repository was found. The public predecessor is [SIGDAO/ihost](https://github.com/SIGDAO/ihost), an AI-agent powered Signum dApp builder. The cookbook compiles a planner / builder / reviewer graph from JSON and does not deploy a dApp.

## ReverseMind

[ReverseMind](https://github.com/andylamgot/reverse-mind) compiles a public URL, an `@username`, or a chat export into a labelled AI simulation. An `@username` uses the public GitHub profile and events today. X timeline ingest is planned and not built. The cookbook mocks those tools.

## SIGDAO / iHashing reward

[Bettermi](https://github.com/SIGDAO/Bettermi) rewards fitness activity with SIGDAO. [iHashing](https://ihashing.hk) builds blockchain academy and dApp work. The cookbook verifies a task, asks for human approval, then records a mock payout. Optional on-chain runtime on `main`: [`smartc/`](smartc.md).
