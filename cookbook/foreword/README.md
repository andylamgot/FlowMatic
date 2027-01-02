# Foreword

Built with Flowmatic: real product patterns.

No public Foreword repository was found under `andylamgot`, `SIGDAO`, or `IHASHING-ACADEMY`. The public predecessor is [SIGDAO/ihost](https://github.com/SIGDAO/ihost): an AI-agent powered Signum dApp builder. This example follows only the requested Foreword pattern: a planner / builder / reviewer flow compiled from JSON. It does not deploy a dApp.

```mermaid
flowchart LR
  Planner -->|planned| Builder
  Builder -->|built| Reviewer
  Reviewer -->|revise| Builder
  Reviewer -->|accept| done[end]
```

The graph lives in [`workflow.json`](workflow.json) and is compiled at runtime by `WorkflowCompiler`.

## Run

```bash
./gradlew :cookbook:runForeword
```

Mock LLM by default. Set `OPENAI_API_KEY` for a real OpenAI-compatible provider.
