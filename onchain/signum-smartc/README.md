# Flowmatic SmartC

SmartC runtime for running a Flowmatic workflow as a Signum smart contract. Source lives in `onchain/signum-smartc/`.

- Runtime template: `src/flowmatic.smart.c`
- Examples: `examples/approval.smart.c`, `examples/branching.smart.c`, `examples/cycle.smart.c`
- JSON converter: `tools/json-to-smartc.mjs`
- Compile: `npm run compile`
- Simulate: `npm test`

```bash
npm ci
npm run compile
npm test
```

Nothing in this folder deploys to a network. See the docs page [Smart contracts (Signum SmartC)](https://andylamgot.github.io/FlowMatic/smartc/).
