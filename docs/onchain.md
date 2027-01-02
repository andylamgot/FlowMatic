# On-chain

Flowmatic AI agents always run off-chain. Kotlin, C, C#, Swift, and the other language runtimes execute the agent and the workflow logic. The contracts under `onchain/` are optional. They hold tamper-proof workflow steps and payouts.

The two engines share the [JSON workflow schema](json-workflow.md) and the same action codes: `SUCCESS` 1, `FAIL` 2, `APPROVED` 3, `REJECTED` 4, `RETRY` 5. A target of `0` or `null` ends a run.

The usual pattern is an off-chain agent posting its result, the contract approving that step, and the contract paying.

| Chain | Folder | Docs |
| --- | --- | --- |
| Signum | `onchain/signum-smartc/` | [Smart contracts (Signum SmartC)](smartc.md) |
| EVM | `onchain/evm-solidity/` | [Smart contracts (Solidity / EVM)](solidity.md) |

This repository does not deploy either contract to a network.
