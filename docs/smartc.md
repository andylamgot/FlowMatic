# Smart contracts (Signum SmartC)

Flowmatic can run a small workflow as a Signum smart contract. See [On-chain](onchain.md). The contract is written in SmartC, the restricted C dialect compiled by [SmartC](https://github.com/deleterium/SmartC) (`smartc-signum-compiler`). Source, examples, the JSON converter, and simulator tests live in the `onchain/signum-smartc/` folder of [the Flowmatic repository](https://github.com/andylamgot/FlowMatic).

A Signum contract wakes when an incoming transaction pays at least its activation amount. Each wake-up runs until the contract sleeps, and the chain charges a fee for every instruction. Flowmatic therefore keeps the graph in fixed tables and advances a step machine one transaction at a time.

## How the model maps

| Flowmatic | On-chain form |
| --- | --- |
| Node `prep` / `exec` / `post` | One table row. Built-in `exec` reads the row, performs the action, and returns an action code. |
| Action-labelled edge | `edgeSrc`, `edgeAction`, `edgeTgt`. Target `0` ends the run, matching a JSON `null` target. |
| Shared store | Eight `long` slots, `shared[0]` through `shared[7]`. |
| Flow run | `status`, `currentNode`, `steps`, `startBlock`. |
| Retry | `nodeRetry`. Only `SendSigna` and `SendToken` retry a `FAIL`. A failed check is a branch. |
| Batch node | `Batch` increments a slot and returns `RETRY` until the count reaches the limit. |
| Max steps and timeout | `maxSteps`, `maxStepsPerTx`, `timeoutBlocks`. |
| JSON compiler | `onchain/signum-smartc/tools/json-to-smartc.mjs` bakes a graph into the runtime, or emits owner configuration transactions. |

Action codes are `long` constants: `SUCCESS` 1, `FAIL` 2, `APPROVED` 3, `REJECTED` 4, `RETRY` 5, `WAIT` 99. A missing edge ends the run. The run is `DONE` unless the last action was `FAIL`.

Built-in node types:

| Type | Code | Arguments | Result |
| --- | --- | --- | --- |
| `Nop` | 1 | none | `SUCCESS` |
| `Store` | 2 | slot, value | writes the slot |
| `Add` | 3 | slot, delta | adds to the slot |
| `CheckGe` | 4 | slot, minimum | `SUCCESS` or `FAIL` |
| `CheckAmount` | 5 | minimum surplus in NQT | compares the amount above activation |
| `CheckSender` | 6 | account id | compares the sender of the current transaction |
| `SendSigna` | 7 | amount NQT, recipient (`0` means the account that started the run) | sends Signa |
| `SendToken` | 8 | quantity, asset id, recipient (`0` means the starter) | sends an asset |
| `Emit` | 9 | code, recipient (`0` means the starter) | sends a four-long message: code, node, status, and steps at the moment of the emit |
| `Wait` | 10 | approver account (`0` means the owner) | pauses until `SIGNAL` |
| `Batch` | 11 | slot, limit | counts up, then `SUCCESS` |
| `User` | 100 | user-defined | override `userExec` |

## Transaction protocol

Each activating transaction carries four little-endian `long` values in the message.

| Opcode | Code | Who | Arguments |
| --- | --- | --- | --- |
| `START` | 1 | owner, or anyone if public start is on | `shared[0]` input |
| `STEP` | 2 | anyone | continue a run that stopped at `maxStepsPerTx` |
| `SIGNAL` | 3 | the wait approver, or the owner when the approver is `0` | action code |
| `SET_NODE` | 10 | owner, while unlocked | index, type, arg0 |
| `SET_NODE2` | 11 | owner, while unlocked | index, arg1, arg2 |
| `SET_EDGE` | 12 | owner, while unlocked | source, action, target |
| `SET_START` | 13 | owner, while unlocked | start node index |
| `SET_LIMITS` | 14 | owner, while unlocked | max steps, steps per tx, timeout blocks |
| `LOCK` | 15 | owner | freeze the tables |
| `RESET` | 16 | owner | return the machine to idle |

`START` stores the input, sets the current node, and runs up to `maxStepsPerTx` nodes. A `Wait` node stops with status `WAITING`. The next `SIGNAL` follows the matching edge and continues.

Status codes: idle 0, running 1, waiting 2, done 3, failed 4, max steps 5, timeout 6.

## Limits forced by SmartC

SmartC contracts use `long` values. There is no floating point, no heap, and no `malloc`. Variables are static. The stack is small, so the runtime uses loops and a fixed call depth.

The tables hold at most 8 nodes and 16 edges. A run stops at `maxSteps` even if the graph cycles. One transaction runs at most `maxStepsPerTx` nodes, so a long graph cannot spend the whole contract balance in a single wake-up. `timeoutBlocks` stops a run that stays open too long, measured in Signum blocks.

The compiled program must fit in 10240 bytes. The runtime template and the examples stay under that limit. SmartC cannot `#include` local files, so each example is a full copy of the runtime with the graph assigned at startup.

`getAmount` returns the transaction amount minus the activation amount. `CheckAmount` compares that surplus. A payment of 1 SIGNA with a 2 SIGNA activation must send 3 SIGNA.

## Examples

- `onchain/signum-smartc/examples/approval.smart.c` — linear approval. Check the payment, wait for the owner, pay 0.25 SIGNA to the starter, or emit a reject notice.
- `onchain/signum-smartc/examples/branching.smart.c` — `CheckGe` on `shared[0]`. Success stores 100. Fail stores 200. Both paths emit a notice.
- `onchain/signum-smartc/examples/cycle.smart.c` — a self-edge that stops when `maxSteps` is 3.

Regenerate a baked contract from JSON:

```bash
cd onchain/signum-smartc
npm ci
node tools/json-to-smartc.mjs examples/approval.json \
  --out examples/approval.smart.c \
  --config-out examples/approval.config.json
```

The JSON uses the same `start_node_id`, `nodes`, and `edges` fields as the [JSON workflow schema](json-workflow.md). Node `type` must be one of the built-in names above. Extra fields are `arg0`, `arg1`, `arg2`, and `max_retries`. Optional graph fields: `max_steps`, `max_steps_per_tx`, `timeout_blocks`, `allow_public_start`, `lock_config`, `program_name`, `activation_amount`.

## Open an example in SmartC Studio

1. Open [SmartC Studio](https://smartc-studio.signum-network.dev/) or the [SmartC web IDE](https://smartc.signum-network.dev/). The Studio quick start is at [docs.smartc-studio.signum-network.dev](https://docs.smartc-studio.signum-network.dev/quick-start/).
2. Create a SmartC contract and paste `onchain/signum-smartc/examples/approval.smart.c` or `onchain/signum-smartc/examples/branching.smart.c`.
3. Compile with SmartC 2.3.0. Confirm the code size is at most 10240 bytes.
4. To try the runtime without a baked graph, paste `onchain/signum-smartc/src/flowmatic.smart.c` and send the transactions in `examples/approval.config.json`.

Local compile and simulation, with no network deploy:

```bash
cd onchain/signum-smartc
npm ci
npm run compile
npm test
```

`npm run compile` uses `smartc-signum-compiler` 2.3.0. `npm test` drives [SC-Simulator](https://github.com/deleterium/SC-Simulator) (`smartc-signum-simulator` 3.1.0): it deploys the contract in the simulator, sends transactions, and checks memory and outgoing payments.

## Deploy

This repository does not deploy to any network. When you deploy yourself:

1. Compile the contract and note the activation amount. The examples use 2 SIGNA.
2. Create the contract from SmartC Studio or another Signum client. The creator becomes the Flowmatic owner.
3. Fund the contract with enough Signa to cover instruction fees and any `SendSigna` payouts. The approval example pays 0.25 SIGNA on the success path.
4. If the graph is not baked in, send the owner configuration transactions, then `LOCK`.
5. Start a run with an `START` transaction whose amount is at least the activation amount. For the approval example, add the payment you want `CheckAmount` to see.
6. If the run is waiting, the owner sends `SIGNAL` with `APPROVED` (3) or `REJECTED` (4).

Messages are four 64-bit little-endian integers. Opcode 1 with a zero input is the hex string `0100000000000000` followed by 24 zero bytes.

## Cost and safety

- Every instruction costs a fee, paid from the contract balance. If the balance cannot pay the next instruction, the contract freezes until it is funded again.
- `maxSteps` caps the whole run. `maxStepsPerTx` caps one wake-up. A cycle hits `maxSteps` and stops with status 5.
- `timeoutBlocks` stops a waiting or partial run after that many blocks.
- Configuration transactions are owner-only and ignored after `LOCK`.
- `SIGNAL` is accepted only from the configured approver.
- `SendSigna` and `SendToken` fail when the contract balance or asset quantity is too small. Those sends retry up to `max_retries`.
- `catch` sends the remaining balance to the creator if the contract hits an error.
- Public start is off on the empty runtime. Baked examples turn it on so a test account can start a run. Leave it off when only the owner should start the flow.
- Do not put secrets in contract messages. Messages and balances are public on the chain.
