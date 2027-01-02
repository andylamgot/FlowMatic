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

## Cloudflare

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

The Worker exposes `GET /health` and `POST /v1/run`. Set `OPENAI_API_KEY` with Wrangler secrets; do not commit keys. Details: [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/).

## On-chain

Agents run off-chain. Optional contracts under [`onchain/`](onchain/) hold workflow steps and payouts. Both engines share the workflow JSON format and action codes. Details: [On-chain](https://andylamgot.github.io/FlowMatic/onchain/).

### Signum SmartC

```bash
cd onchain/signum-smartc
npm ci
npm run compile
npm test
```

Details: [Smart contracts (Signum SmartC)](https://andylamgot.github.io/FlowMatic/smartc/).

### Solidity / EVM

```bash
cd onchain/evm-solidity
forge install foundry-rs/forge-std --no-git
forge test
```

The engine stores workflow graphs on-chain and advances isolated runs as a state machine. Details: [Smart contracts (Solidity / EVM)](https://andylamgot.github.io/FlowMatic/solidity/).

## Documentation

- [Home](https://andylamgot.github.io/FlowMatic/)
- [Core concepts](https://andylamgot.github.io/FlowMatic/core-concepts/)
- [JSON workflow schema](https://andylamgot.github.io/FlowMatic/json-workflow/)
- [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/)
- [On-chain](https://andylamgot.github.io/FlowMatic/onchain/)
- [Smart contracts (Signum SmartC)](https://andylamgot.github.io/FlowMatic/smartc/)
- [Smart contracts (Solidity / EVM)](https://andylamgot.github.io/FlowMatic/solidity/)
- [API reference](https://andylamgot.github.io/FlowMatic/api/)

## License

MIT. See [LICENSE](LICENSE).
