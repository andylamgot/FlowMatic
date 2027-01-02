#!/usr/bin/env python3
import json
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
DUMP = os.environ.get("FLOWMATIC_SIGNAAI_DUMP")
if not DUMP:
    sys.stderr.write("FLOWMATIC_SIGNAAI_DUMP is required\n")
    sys.exit(2)

from signaai.verify import hash_content
from signaai.protocol import (
    build_sigproof,
    build_escrow_create,
    build_escrow_fund,
    build_escrow_submit,
    build_escrow_release,
    build_escrow_refund,
    build_arbit_open,
)
from signaai.at_escrow import build_data_field_for_deadline, encode_long_le, AT_CODE_HEX
from signaai.api import nqt


def run_dump(args):
    out = subprocess.check_output([DUMP] + args, text=True)
    return out.replace("\r\n", "\n")


def check(name, got, expected):
    if got != expected:
        sys.stderr.write(f"MISMATCH {name}\nC:\n{got!r}\nPython:\n{expected!r}\n")
        raise SystemExit(1)
    print(f"ok {name}")


cases = [
    ("hello", None, ""),
    ("hello", "", "task:one"),
    ("answer", "https://b, https://a", "task-1"),
    ("", None, ""),
    ("unicode café", "src:2,src:1", "label:with:colons-and-more-than-forty-characters-xxxx"),
    ("agent output", "", "task-1"),
]

for content, sources, label in cases:
    py = hash_content(content, sources)
    c_hash = run_dump(["hash", content, sources or ""])
    expected = f"{py['content_hash']}\n{py['sources_hash']}\n{py['combined_hash']}\n"
    check(f"hash {content!r} {sources!r}", c_hash, expected)
    msg = build_sigproof(py["content_hash"], py["sources_hash"], label)
    c_msg = run_dump(["sigproof", content, sources or "", label])
    check(f"sigproof {content!r} {label!r}", c_msg, msg + "\n")
    from signaai.protocol import parse_sigproof
    parsed = parse_sigproof(c_msg.strip())
    if parsed.content_hash != py["content_hash"] or parsed.sources_hash != py["sources_hash"]:
        raise SystemExit("SignaAI parser rejected C SIGPROOF")

check(
    "escrow create",
    run_dump(["escrow", "create", "abcd1234efgh5678", "S-WORKER", "100000000", "taskhash", "1234", "S-OPERATOR"]),
    build_escrow_create("abcd1234efgh5678", "S-WORKER", 100000000, "taskhash", 1234, "S-OPERATOR") + "\n",
)
check(
    "escrow create with description",
    run_dump(["escrow", "create", "abcd1234efgh5678", "S-WORKER", "100000000", "taskhash", "1234", "", "do the work"]),
    build_escrow_create("abcd1234efgh5678", "S-WORKER", 100000000, "taskhash", 1234, "", "do the work") + "\n",
)
check("escrow fund", run_dump(["escrow", "fund", "abcd1234efgh5678"]), build_escrow_fund("abcd1234efgh5678") + "\n")
check(
    "escrow submit",
    run_dump(["escrow", "submit", "abcd1234efgh5678", "resulthash", "txid"]),
    build_escrow_submit("abcd1234efgh5678", "resulthash", "txid") + "\n",
)
check(
    "escrow release",
    run_dump(["escrow", "release", "abcd1234efgh5678", "S-WORKER"]),
    build_escrow_release("abcd1234efgh5678", "S-WORKER") + "\n",
)
check(
    "escrow refund",
    run_dump(["escrow", "refund", "abcd1234efgh5678", "S-PAYER"]),
    build_escrow_refund("abcd1234efgh5678", "S-PAYER") + "\n",
)
check(
    "arbit open",
    run_dump(["escrow", "arbit", "abcd1234efgh5678", "S-PAYER", "reasonhash"]),
    build_arbit_open("abcd1234efgh5678", "S-PAYER", "reasonhash") + "\n",
)
check("encode long 42", run_dump(["at", "long", "42"]), encode_long_le(42) + "\n")
check("encode long 1000", run_dump(["at", "long", "1000"]), encode_long_le(1000) + "\n")
pre = "00" * 32
check(
    "at data field",
    run_dump(["at", pre, "42", "1000"]),
    build_data_field_for_deadline(pre, 42, 1000) + "\n",
)
check("at code", run_dump(["atcode"]), AT_CODE_HEX.replace("\n", "").replace(" ", "") + "\n")
for amount in ["1", "1.0", "0.00000001", "12.5", "0.05", "1.1"]:
    check(f"nqt {amount}", run_dump(["nqt", amount]), str(nqt(amount)) + "\n")

print("compatibility checks passed")
print(json.dumps({"cases": len(cases), "dump": DUMP}))
