#!/usr/bin/env python3
import os
import sys

from signaai.crypto import generate_sign_keys, generate_signature, generate_signed_transaction_bytes

secret = os.environ.get("SIGNAAI_TESTNET_SECRET", "")
if not secret:
    sys.stderr.write("SIGNAAI_TESTNET_SECRET is required\n")
    sys.exit(2)
unsigned = sys.stdin.read().strip()
if not unsigned:
    sys.stderr.write("unsigned transaction hex is required on stdin\n")
    sys.exit(2)
keys = generate_sign_keys(secret)
signature = generate_signature(unsigned, keys["signPrivateKey"])
sys.stdout.write(generate_signed_transaction_bytes(unsigned, signature))
