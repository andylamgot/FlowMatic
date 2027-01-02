# Deploying on Cloudflare

Flowmatic ships a Worker in `worker/` that compiles Kotlin to JavaScript and runs JSON workflows over HTTP. Source: [worker/](https://github.com/andylamgot/FlowMatic/tree/main/worker).

## Why Kotlin/JS

Workers execute JavaScript in V8 isolates. They cannot load a JVM. Compiling the Flowmatic core with Kotlin/JS IR produces an ES module that Wrangler deploys with `wrangler deploy`. That keeps the runtime on the edge, avoids container cold starts, and stays inside the current 64 MiB uncompressed Worker size limit.

A JVM service on Cloudflare Containers would also work, but it needs Docker, a container-capable plan, and a longer cold start. This API is request/response workflow execution, so the Worker path is the better fit.

## HTTP API

`GET /health`

```json
{"ok":true,"name":"Flowmatic","version":"0.1.0"}
```

`POST /v1/run`

```json
{
  "workflow": {
    "start_node_id": "primary_cloud_ai",
    "nodes": [
      {"id": "primary_cloud_ai", "type": "CloudLLM", "model": "gpt-4o"},
      {"id": "local_backup_ai", "type": "LocalLLM"}
    ],
    "edges": [
      {"source": "primary_cloud_ai", "action": "SUCCESS", "target": null},
      {"source": "primary_cloud_ai", "action": "FAIL", "target": "local_backup_ai"},
      {"source": "local_backup_ai", "action": "SUCCESS", "target": null}
    ]
  },
  "input": {"prompt": "Summarize Flowmatic in one sentence."}
}
```

Registered Worker types: `CloudLLM`, `LocalLLM`, `Echo`.

If `OPENAI_API_KEY` is not set, `CloudLLM` returns `FAIL` and the sample graph uses `LocalLLM`.

## Build and dry-run

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

Wrangler config lives in `worker/wrangler.jsonc`. Compatibility date is `2026-12-31`. Logs and traces are enabled.

## Secrets

Never commit API keys. Copy `worker/.dev.vars.example` to `worker/.dev.vars` for local development. After the owner creates a Cloudflare account:

```bash
cd worker
npx wrangler secret put OPENAI_API_KEY
npx wrangler deploy
```

CI builds the Worker and does not deploy it.

## Limits

Workers Free allows 10 ms of CPU per request. Paid plans default to 30 seconds of CPU, configurable up to 5 minutes. Flowmatic's own timeout and max-steps limits still apply inside the Worker. Keep workflow graphs small enough for the plan you deploy to.
