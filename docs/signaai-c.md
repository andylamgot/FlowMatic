# SignaAI (C)

Flowmatic runs the agent workflow. [SignaAI](https://github.com/folkerds13/signaai) records proof and payment on Signum. The optional C module in `c/signaai/` stamps a step output and drives a SignaAI-compatible AT escrow. The core C library stays dependency-free: this module is off unless `FLOWMATIC_WITH_SIGNAAI=ON`.

SignaAI is MIT licensed. Protocol strings, hash construction, AT bytecode, and the AT data layout follow SignaAI 0.3.1. See [THIRD_PARTY_NOTICES](https://github.com/andylamgot/FlowMatic/blob/main/THIRD_PARTY_NOTICES).

## Build

```bash
cmake -S c -B c/build-signaai -DFLOWMATIC_WITH_SIGNAAI=ON
cmake --build c/build-signaai
./c/build-signaai/flowmatic_signaai_tests
./c/build-signaai/flowmatic_signaai_workflow
```

The example uses a mock Signum transport. It runs three paths: approved release, rejected refund, and agent-fail refund.

## Callbacks

The module does not open sockets and does not take a passphrase. The caller supplies:

- `fm_signaai_http_fn` for Signum `/api` GET and POST
- `fm_signaai_sign_fn` for the payer
- optional `worker_sign` for the escrow worker

The module converts SIGNA to NQT, fails over across the configured nodes, builds unsigned transactions with the account public key, asks the signer for signed bytes, and broadcasts them. A JSON node error fails over to the next node. A protocol rejection such as insufficient funds is reported without trying the other nodes. An empty or non-hex signer result fails and is not broadcast. Passphrases and private keys stay in the caller.

Default network is testnet (`https://europe3.testnet.signum.network`). Any mainnet node requires `allow_mainnet` set to 1, including a custom `nodes` URL whose host is a known mainnet node or whose `getConstants` response is not testnet. A node that cannot be verified as testnet is refused unless `allow_mainnet` is 1.

## Node types

`fm_signaai_register` adds these types to the JSON compiler registry:

| Type | What it does | Actions |
| --- | --- | --- |
| `SignaAIStamp` | SHA-256 the store value named by `content_key` (default `answer`), optionally hash `sources`, and send `SIGPROOF:v1:<content_hash>:<sources_hash>:<label>` to the payer account | `SUCCESS`, `FAIL` |
| `SignaAIEscrowCreate` | Deploy the SignaAI escrow AT, fund it, and record `ESCROW:CREATE` / `ESCROW:FUND` | `SUCCESS`, `FAIL` |
| `SignaAIEscrowRelease` | Worker submits the 32-byte preimage to the AT, then records `ESCROW:SUBMIT` / `ESCROW:RELEASE` | `SUCCESS`, `FAIL` |
| `SignaAIEscrowRefund` | Record `ARBIT_OPEN` and `ESCROW:REFUND`, and drop the preimage so the worker cannot release | `SUCCESS`, `FAIL` |

A review node in the example returns `APPROVED` or `REJECTED`. Those shared action codes choose release or refund.

Stamp writes `signaai_stamp_tx`, `signaai_content_hash`, and `signaai_sources_hash`. Create writes `signaai_escrow_id`, `signaai_at_address`, `signaai_deploy_tx`, `signaai_fund_tx`, and `signaai_deadline_block`. The preimage stays on the client handle and is not written to the shared store.

The stamp message is the same format SignaAI's verifier parses. Sources are split on commas, trimmed, empty entries dropped, sorted, and joined with `|`, matching `signaai.verify.hash_content`.

## Escrow contract

The AT releases when the worker submits the preimage whose SHA-256 matches the deployed data field. Create funds the AT whose creation id matches the deploy transaction, or the first `SignaAIEscrow` AT when the node omits that id. After the deadline block the AT refunds the payer. Deadline length is `max(1, ceil(minutes / 4))` blocks, matching SignaAI. A dispute before the deadline cannot pull funds out of the AT early; the refund node records the SignaAI arbitration and refund messages and drops the preimage so a later release cannot submit it.

## Compatibility check

```bash
pip install signaai==0.3.1
FLOWMATIC_SIGNAAI_DUMP=./c/build-signaai/flowmatic_signaai_dump \
  python3 c/signaai/tests/compat_signaai.py
```

The script compares C hashes, `SIGPROOF` messages, escrow protocol strings, NQT conversion, AT data fields, and AT bytecode with the installed SignaAI package.

## Testnet

`flowmatic_signaai_testnet` skips unless `SIGNAAI_TESTNET_SECRET` is set. When it runs it also needs `SIGNAAI_TESTNET_ACCOUNT` and `SIGNAAI_TESTNET_PUBLIC_KEY`. It refuses any `SIGNUM_NETWORK` other than `testnet`. Do not put secrets in the repository.
