# Flowmatic Cloudflare Worker

This Worker accepts a JSON workflow plus input, compiles the graph with the Flowmatic registry, and returns the shared store.

## Why Kotlin/JS on Workers

Cloudflare Workers run JavaScript in V8 isolates. There is no JVM on the isolate, so a Kotlin Multiplatform `js(IR)` target is the direct production path: the same Flowmatic core that the JVM tests exercise compiles to an ES module that Wrangler can deploy. Containers could host a JVM service, but they add Docker, cold starts, and a paid-plan dependency that this request/response API does not need.

## Endpoints

- `GET /health` — liveness
- `POST /v1/run` — body: `{ "workflow": { ... }, "input": { ... } }`

If `OPENAI_API_KEY` is missing, `CloudLLM` returns `FAIL` and the sample graph falls through to `LocalLLM`.

## Build

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

Do not deploy from CI. The owner deploys after creating a Cloudflare account and setting secrets.

```bash
npx wrangler secret put OPENAI_API_KEY
npx wrangler deploy
```
