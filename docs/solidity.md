# Smart contracts (Solidity / EVM)

Flowmatic can run a workflow as an EVM smart contract. The engine lives in the `onchain/evm-solidity/` folder of [the Flowmatic repository](https://github.com/andylamgot/FlowMatic). A workflow is a graph of nodes and action-labelled edges stored on-chain. Each transaction advances a run as a state machine.

This runtime pairs with the Signum SmartC runtime as an on-chain set. See [On-chain](onchain.md). Both keep the same Flowmatic ideas: nodes, action-labelled successors, a `null` / `0` target that ends a run, retries, and a max-steps guard. Action codes match across the two engines: `SUCCESS` 1, `FAIL` 2, `APPROVED` 3, `REJECTED` 4, `RETRY` 5. The JSON converter accepts the same `start_node_id`, `nodes`, and `edges` fields as the [JSON workflow schema](json-workflow.md).

## How the model maps

| Flowmatic | On-chain form |
| --- | --- |
| Node `prep` / `exec` / `post` | Built-in node types, or an adapter contract that implements `IFlowmaticNode`. |
| Action-labelled edge | `(source, action, target)`. Target `0` ends the run. |
| Shared store | Sixteen `uint256` slots per run. |
| Flow run | `status`, `currentNode`, `steps`, `startedAt`, isolated by `runId`. |
| Retry | Transfer and adapter nodes retry a failed `exec` up to `maxRetries`. Each attempt counts toward `maxSteps`. A failed check is a branch. |
| Max steps and timeout | `maxSteps`, `maxStepsPerTx`, `timeoutSeconds`. |
| JSON compiler | `onchain/evm-solidity/tools/json_to_calldata.py` emits `registerWorkflow` calldata. |

Built-in node types:

| Type | Code | Role |
| --- | --- | --- |
| `Nop` | 1 | Returns `SUCCESS`. |
| `Store` | 2 | Writes a slot. |
| `Add` | 3 | Adds to a slot. |
| `CheckGe` | 4 | `SUCCESS` if the slot is at least `minValue`, else `FAIL`. |
| `CheckValue` | 5 | Compares ETH paid on `startRun`. |
| `CheckSender` | 6 | Compares the run starter. |
| `TransferNative` | 7 | Sends ETH. Recipient `address(0)` means the starter. |
| `TransferERC20` | 8 | Sends an ERC-20. Handles tokens that return no data. |
| `Approve` | 9 | Waits until `threshold` distinct approvers call `approve`, or an approver or the owner calls `reject`. |
| `Agent` | 10 | Emits `AgentRequested` and waits for the fulfiller to call `fulfill`. |
| `Adapter` | 11 | Calls `IFlowmaticNode.exec` on a configured adapter. |

Status codes: none 0, running 1, waiting 2, done 3, failed 4, max steps 5, timeout 6.

## Transaction protocol

1. Anyone may `registerWorkflow`. The caller becomes the workflow owner.
2. The owner calls `lockWorkflow`. Runs cannot start until the graph is locked.
3. `depositToken` credits ERC-20 inventory to one workflow. `startRun` creates an isolated run and executes up to `maxStepsPerTx` nodes. If `allowPublicStart` is false, only the owner may start.
4. `step` continues a run that stopped at the per-transaction budget. Anyone may crank a running workflow.
5. `approve` / `reject` resume an approval node. `fulfill` resumes an agent node.
6. `expire` closes a running or waiting run after `timeoutSeconds`.

A missing successor, or a target of `0`, ends the run. The run is `DONE` unless the last action was `FAIL` or `REJECTED`. A `default` edge matches only the `default` action. `RETRY` follows a `RETRY` edge when one exists; otherwise the node retries up to `maxRetries`.

## JSON converter

```bash
cd onchain/evm-solidity
python3 tools/json_to_calldata.py examples/approval.json --out examples/approval.calldata.json
```

The converter validates the same graph rules as the Kotlin compiler: missing start node, duplicate ids, unknown types, dangling edges, and duplicate `(source, action)` pairs fail. A `null` target becomes `0`. Node `type` may use the EVM names above. SmartC aliases such as `CheckAmount`, `Wait`, and `SendSigna` map onto `CheckValue`, `Approve`, and `TransferNative`.

## Local build and test

Foundry is required. Nothing in this folder deploys to a network, and the repository stores no keys.

```bash
cd onchain/evm-solidity
forge install foundry-rs/forge-std --no-git
forge build
forge test
forge test --gas-report
```

## Security

- **Run isolation.** Shared slots, retry counters, approval bits, and native escrow live on the `runId`. `TransferNative` spends only that run's `startRun` value. Unspent escrow returns to the starter when the run ends. If the starter rejects the refund, `claimRefund` pays it later. `TransferERC20` spends only that workflow's deposited token inventory.
- **Reentrancy.** `startRun`, `step`, `approve`, `reject`, `fulfill`, `expire`, and `claimRefund` take a lock. View reads stay open so a payout recipient can inspect the run. Tests cover a receiver, an ERC-20, and an adapter that try to re-enter `step`.
- **Checks-effects-interactions.** The run lock is taken before node execution. External calls happen only inside transfer and adapter nodes. A failed call becomes `RETRY` or `FAIL` and does not leave a half-finished successor.
- **Access control.** Only the workflow owner can lock the graph. Approval and agent callbacks check the configured addresses. Public start is off unless the owner enables it at registration.
- **Gas bounds.** `maxSteps` stops a cycle. `maxStepsPerTx` stops one transaction from walking the whole graph. `timeoutSeconds` stops a waiting run that never resumes.
- **Graph commitment.** Registration stores `graphHash = keccak256(abi.encode(nodes, edges, start, limits, allowPublicStart))` so an off-chain copy can be checked against the chain.
- **No secrets.** Calldata, events, and balances are public.

Adapter contracts are untrusted. They can return any action and write run slots, but they cannot mutate another run, unlock a workflow, or bypass the reentrancy lock.

## Pairing with SmartC

Use the same JSON graph on Signum and on an EVM chain when the node types have a counterpart. SmartC stores a smaller table (8 nodes, 16 edges, 8 `long` slots) and advances one Signum activation at a time. The Solidity engine stores a larger table (32 nodes, 64 edges, 16 slots), supports adapter contracts, and uses ETH and ERC-20 transfers. Keep action names identical so an approval graph can move between the two engines with only the payment node renamed.

## Limits

- One engine holds many workflows and runs. It is not a clone-per-workflow factory. Token inventory is per workflow, so two runs of the same workflow share that workflow's deposit.
- Shared state is sixteen integer slots, not a free-form map.
- `via_ir` is on because `registerWorkflow` takes nested calldata structs.
- This repository does not deploy the engine.
