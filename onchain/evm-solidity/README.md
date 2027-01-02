# Flowmatic Solidity

EVM runtime for running a Flowmatic workflow as a smart contract. Source lives in `onchain/evm-solidity/`.

- Engine: `src/FlowmaticEngine.sol`
- Adapter interface: `src/IFlowmaticNode.sol`
- JSON converter: `tools/json_to_calldata.py`
- Examples: `examples/`

```bash
forge install foundry-rs/forge-std --no-git
forge build
forge test
```

Nothing in this folder deploys to a network. See [Smart contracts (Solidity / EVM)](https://andylamgot.github.io/FlowMatic/solidity/).
