# SIGDAO / iHashing on-chain reward

Built with Flowmatic: real product patterns.

Public products this pattern is drawn from:

- [SIGDAO/Bettermi](https://github.com/SIGDAO/Bettermi) and [bettermi.io](https://bettermi.io): a Signum lifestyle dApp that rewards fitness activity with SIGDAO.
- [IHASHING-ACADEMY/ihashing.hk](https://github.com/IHASHING-ACADEMY/ihashing.hk) and [ihashing.hk](https://ihashing.hk): blockchain academy, green Web3 solutions, and dApp development.
- [SIGDAO/sigdao-web3Store](https://github.com/SIGDAO/sigdao-web3Store): list, vote, and invest in Signum dApps.

This cookbook flow verifies a task off-chain (a Bettermi-style fitness goal by default), asks for human approval, then records a **mock** SIGDAO payout. It does not send a Signum transaction.

Optional on-chain runtimes: [`smartc/`](../../smartc/) is on `main`. `onchain/` and SignaAI are not on `main` at the time of writing.

```mermaid
flowchart LR
  Verify -->|verified| Approve
  Verify -->|rejected| Hold
  Approve -->|approve| MockPayout
  Approve -->|reject| Hold
```

CI uses a scripted approver. For a CLI prompt:

```bash
FLOWMATIC_HITL=cli ./gradlew :cookbook:runSigdaoReward
```

Default run:

```bash
./gradlew :cookbook:runSigdaoReward
```
