#!/usr/bin/env python3
"""Convert a Flowmatic JSON workflow into registerWorkflow calldata."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from eth_abi import encode
from eth_hash.auto import keccak

TYPE_CODES = {
    "Nop": 1,
    "Store": 2,
    "Add": 3,
    "CheckGe": 4,
    "CheckValue": 5,
    "CheckAmount": 5,
    "CheckSender": 6,
    "TransferNative": 7,
    "SendNative": 7,
    "SendSigna": 7,
    "TransferERC20": 8,
    "SendToken": 8,
    "Approve": 9,
    "Wait": 9,
    "Agent": 10,
    "Adapter": 11,
    "User": 11,
}

ACTION_CODES = {
    "default": 0,
    "SUCCESS": 1,
    "FAIL": 2,
    "APPROVED": 3,
    "REJECTED": 4,
    "RETRY": 5,
}

NODE_TUPLE = "(uint8,uint8,uint8,uint8,address,address,address,uint256,uint256,address[])"
EDGE_TUPLE = "(uint16,uint8,uint16)"
REGISTER_SIG = f"registerWorkflow({NODE_TUPLE}[],{EDGE_TUPLE}[],uint16,uint32,uint16,uint64,bool)"
LOCK_SIG = "lockWorkflow(uint256)"
ZERO = "0x0000000000000000000000000000000000000000"


def fail(message: str) -> None:
    raise SystemExit(message)


def as_int(value, default=0) -> int:
    if value is None:
        return default
    if isinstance(value, bool):
        fail("boolean is not a numeric field")
    return int(value)


def as_addr(value) -> str:
    if value in (None, "", 0, "0"):
        return ZERO
    text = str(value)
    if not text.startswith("0x") or len(text) != 42:
        fail(f"invalid address: {value}")
    return text


def selector(sig: str) -> bytes:
    return keccak(sig.encode())[:4]


def load_definition(path: Path) -> dict:
    data = json.loads(path.read_text())
    if "start_node_id" not in data:
        fail("Workflow is missing start_node_id")
    nodes = data.get("nodes")
    if not isinstance(nodes, list) or not nodes:
        fail("Workflow has no nodes")
    return data


def convert(definition: dict) -> dict:
    nodes_in = definition["nodes"]
    ids = []
    index = {}
    encoded_nodes = []
    for i, spec in enumerate(nodes_in):
        node_id = spec.get("id")
        node_type = spec.get("type")
        if not node_id:
            fail("A node is missing id")
        if node_id in index:
            fail(f"Duplicate node id '{node_id}'")
        if node_type not in TYPE_CODES:
            fail(f"Unknown node type '{node_type}' for node '{node_id}'")
        index[node_id] = i + 1
        ids.append(node_id)
        approvers = [as_addr(a) for a in spec.get("approvers", [])]
        type_code = TYPE_CODES[node_type]
        slot = as_int(spec.get("slot"), 0)
        amount_default = spec.get("arg0") if node_type in (
            "Store",
            "Add",
            "TransferNative",
            "SendNative",
            "SendSigna",
            "TransferERC20",
            "SendToken",
        ) else 0
        min_default = spec.get("arg0") if node_type in ("CheckGe", "CheckValue", "CheckAmount") else 0
        encoded_nodes.append(
            (
                type_code,
                as_int(spec.get("max_retries"), 1),
                slot,
                as_int(spec.get("threshold"), 1 if type_code == 9 else 0),
                as_addr(spec.get("adapter")),
                as_addr(spec.get("token", spec.get("asset"))),
                as_addr(spec.get("account", spec.get("recipient", spec.get("fulfiller", spec.get("arg1"))))),
                as_int(spec.get("amount", spec.get("value", amount_default)), 0),
                as_int(spec.get("min_value", spec.get("minimum", min_default)), 0),
                approvers,
            )
        )

    start_id = definition["start_node_id"]
    if start_id not in index:
        fail(f"start_node_id '{start_id}' does not match any node")

    encoded_edges = []
    seen_edges = set()
    for edge in definition.get("edges") or []:
        source = edge.get("source")
        if source not in index:
            fail(f"Edge source '{source}' does not match any node")
        action_name = edge.get("action") or "default"
        if action_name not in ACTION_CODES and not str(action_name).isdigit():
            fail(f"Unknown action '{action_name}'")
        action = ACTION_CODES.get(action_name, int(action_name) if str(action_name).isdigit() else None)
        target = edge.get("target")
        if target is None:
            target_index = 0
        else:
            if target not in index:
                fail(f"Dangling edge: '{source}' --{action_name}--> '{target}'")
            target_index = index[target]
        key = (index[source], action)
        if key in seen_edges:
            fail(f"Duplicate edge: '{source}' --{action_name}-->")
        seen_edges.add(key)
        encoded_edges.append((index[source], action, target_index))

    max_steps = as_int(definition.get("max_steps"), 1000)
    max_steps_per_tx = as_int(definition.get("max_steps_per_tx"), 8)
    if "timeout_seconds" in definition:
        timeout_seconds = as_int(definition.get("timeout_seconds"), 86400)
    elif "timeout_ms" in definition:
        timeout_ms = as_int(definition.get("timeout_ms"), 0)
        timeout_seconds = max(1, (timeout_ms + 999) // 1000)
    else:
        timeout_seconds = 86400
    allow_public = definition.get("allow_public_start", False)
    if not isinstance(allow_public, bool):
        fail("allow_public_start must be a boolean")

    encoded = encode(
        [f"{NODE_TUPLE}[]", f"{EDGE_TUPLE}[]", "uint16", "uint32", "uint16", "uint64", "bool"],
        [encoded_nodes, encoded_edges, index[start_id], max_steps, max_steps_per_tx, timeout_seconds, allow_public],
    )
    calldata = "0x" + (selector(REGISTER_SIG) + encoded).hex()
    return {
        "register": REGISTER_SIG,
        "calldata": calldata,
        "lock": LOCK_SIG,
        "actions": ACTION_CODES,
        "node_ids": ids,
        "start_index": index[start_id],
        "max_steps": max_steps,
        "max_steps_per_tx": max_steps_per_tx,
        "timeout_seconds": timeout_seconds,
        "allow_public_start": allow_public,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workflow")
    parser.add_argument("--out")
    args = parser.parse_args()
    result = convert(load_definition(Path(args.workflow)))
    text = json.dumps(result, indent=2)
    if args.out:
        Path(args.out).write_text(text + "\n")
    else:
        sys.stdout.write(text + "\n")


if __name__ == "__main__":
    main()
