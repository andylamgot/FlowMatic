# Flowmatic

Production Kotlin runtime for action-based workflows, with a JSON compiler and a Cloudflare Worker.

[Docs](https://andylamgot.github.io/FlowMatic/) · [Repository](https://github.com/andylamgot/FlowMatic)

## What it is

A node reads a shared store, runs compute, writes results, and returns an action. A flow follows those actions until an edge ends. The same core runs on the JVM and compiles to JavaScript for Cloudflare Workers.

## Quick start

JDK 17+ is required.

```bash
git clone https://github.com/andylamgot/FlowMatic.git
cd FlowMatic
./gradlew :core:jvmTest :examples:jvmTest
./gradlew :examples:runHello
```

```kotlin
val shared = mutableMapOf<String, Any?>()
Flow(HelloNode()).run(shared)
```

See [examples/](examples/) for branching, batch map-reduce, and JSON workflows.

## C

`c/` holds a portable C11 library for servers, desktops, mobile, and embedded devices. It builds static and shared libraries with CMake and has no required third-party dependencies.

```bash
cmake -S c -B c/build -DFLOWMATIC_WITH_THREADS=ON
cmake --build c/build
./c/build/flowmatic_tests
./c/build/flowmatic_hello
```

Details: [C](https://andylamgot.github.io/FlowMatic/c/). Optional SignaAI nodes: [SignaAI (C)](https://andylamgot.github.io/FlowMatic/signaai-c/).

## Cloudflare

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

The Worker exposes `GET /health` and `POST /v1/run`. Set `OPENAI_API_KEY` with Wrangler secrets; do not commit keys. Details: [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/).

## Signum smart contracts

`smartc/` holds a SmartC runtime that runs a Flowmatic graph as a Signum smart contract. Compile and simulate locally; this repository does not deploy to a network.

```bash
cd smartc
npm ci
npm run compile
npm test
```

Details: [Smart contracts (Signum SmartC)](https://andylamgot.github.io/FlowMatic/smartc/).

## Documentation

- [Home](https://andylamgot.github.io/FlowMatic/)
- [Core concepts](https://andylamgot.github.io/FlowMatic/core-concepts/)
- [JSON workflow schema](https://andylamgot.github.io/FlowMatic/json-workflow/)
- [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/)
- [C](https://andylamgot.github.io/FlowMatic/c/)
- [SignaAI (C)](https://andylamgot.github.io/FlowMatic/signaai-c/)
- [Smart contracts (Signum SmartC)](https://andylamgot.github.io/FlowMatic/smartc/)
- [API reference](https://andylamgot.github.io/FlowMatic/api/)

## License

MIT. See [LICENSE](LICENSE).
