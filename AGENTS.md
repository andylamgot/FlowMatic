# Agent rules for Flowmatic

Read this file before editing the runtime, cookbook, Worker, SmartC, or docs.

## Runtime

- A node implements `prep`, `exec`, and `post`. `exec` should not read or write the shared store.
- `post` returns an action string. A missing successor ends the run.
- Keep retries on `Node.maxRetries`. Use `execFallback` when the primary compute path can fail.
- Pass a fresh shared map into every run. Do not store tenant params on a shared node instance.
- Leave `RunLimits` on. Defaults are 30 seconds and 1,000 steps.

## Cookbook

- Default to the deterministic mock LLM. Real providers are optional and come from `OPENAI_API_KEY`.
- Do not invent product features, users, or numbers. If a public repo is missing, keep the example generic and say so in the README.
- Reverse Prompt's public app analyses GitHub repositories and websites. The cookbook example is snippet-based on purpose.
- ReverseMind `@username` ingest uses public GitHub profile and events today. X timeline ingest is not built. Label every persona as an AI simulation.
- Reward payouts in the cookbook are mocked. Do not send a Signum transaction from these examples.

## Claims

- Measure before writing a size, test count, or dependency count into the README.
- Do not add third-party badges, star counts, or user counts.
- GitHub Pages is not enabled; link `docs/` in this repository.

## Checks

```bash
./gradlew :core:jvmTest :core:jsNodeTest :examples:jvmTest :cookbook:jvmTest
./gradlew :worker:assembleWorker
cd smartc && npm ci && npm test
python3 scripts/check_links.py
mkdocs build --strict
```

## Out of scope on `main`

Do not add `c/`, `swift/`, `dotnet/`, or `onchain/` unless those trees have landed on `main`. Open language ports stay in review on their own pull requests.
