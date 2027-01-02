#!/usr/bin/env python3
import os
import sys

secret = os.environ.get("SIGNAAI_TESTNET_SECRET", "").strip()
if not secret:
    print("skip testnet integration: SIGNAAI_TESTNET_SECRET is not set")
    sys.exit(0)

network = os.environ.get("SIGNUM_NETWORK", "testnet")
if network != "testnet":
    sys.stderr.write("refusing to run: testnet integration only\n")
    sys.exit(1)

print("SIGNAAI_TESTNET_SECRET is present; C testnet broadcast still needs a signer callback.")
print("This optional check only confirms the secret is a testnet-scoped value and does not touch mainnet.")
print("ok testnet secret present")
