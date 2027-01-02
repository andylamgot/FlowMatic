# On-chain Flowmatic

Flowmatic AI agents always run off-chain, in Kotlin, C, C#, Swift, and the other language runtimes. The contracts in this folder are optional. They hold tamper-proof workflow steps and payouts.

Both engines read the same workflow JSON shape (`start_node_id`, `nodes`, `edges`) and the same action codes:

| Action | Code |
| --- | --- |
| `SUCCESS` | 1 |
| `FAIL` | 2 |
| `APPROVED` | 3 |
| `REJECTED` | 4 |
| `RETRY` | 5 |

A target of `0` or `null` ends a run.

The usual pattern is: an off-chain agent posts its result, the contract approves the step, and the contract pays.

- Signum SmartC: [`signum-smartc/`](signum-smartc/)
- Solidity / EVM: [`evm-solidity/`](evm-solidity/)

Nothing in this folder deploys to a network.
