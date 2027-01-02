import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
import test from "node:test";
import { compileSource, instructionCount } from "../tools/smartc-api.mjs";
import { convertWorkflow } from "../tools/json-to-smartc.mjs";
import {
    ACT,
    ACTIVATION,
    CONTRACT,
    CREATOR,
    OP,
    ST,
    STRANGER,
    USER,
    contractTxs,
    loadContract,
    messageHex,
    readArray,
    readVar,
    sendAndRun,
} from "../tools/sim.mjs";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");

function source(rel) {
    return readFileSync(join(root, rel), "utf8");
}

function compileFile(rel) {
    const result = compileSource(source(rel));
    assert.ok(result.codeBytes <= 10240, `${rel} is ${result.codeBytes} bytes`);
    assert.ok(instructionCount(result.assembly) > 0);
    return result;
}

test("every SmartC contract compiles under the 10240 byte limit", () => {
    for (const rel of [
        "src/flowmatic.smart.c",
        "examples/approval.smart.c",
        "examples/branching.smart.c",
        "examples/cycle.smart.c",
    ]) {
        compileFile(rel);
    }
});

test("converter rejects a graph larger than the on-chain tables", () => {
    const nodes = Array.from({ length: 9 }, (_, i) => ({ id: `n${i}`, type: "Nop" }));
    assert.throws(
        () => convertWorkflow({ start_node_id: "n0", nodes, edges: [] }, source("src/flowmatic.smart.c")),
        /at most 8 nodes/,
    );
});

test("branching success path stores 100 and finishes", () => {
    const node = loadContract(source("examples/branching.smart.c"));
    sendAndRun(node, [{ sender: USER, amount: ACTIVATION, messageHex: messageHex(OP.START, 1) }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    assert.equal(readVar(node, "steps"), 3n);
    assert.equal(readArray(node, "shared", 0), 1n);
    assert.equal(readArray(node, "shared", 1), 100n);
    const outs = contractTxs(node);
    assert.equal(outs.length, 1);
    assert.equal(outs[0].recipient, USER);
    // Emit runs inside the node, before the step counter and DONE status update.
    assert.deepEqual(outs[0].messageArr, [1n, 4n, ST.RUNNING, 2n]);
});

test("branching fail path stores 200 and notifies the starter", () => {
    const node = loadContract(source("examples/branching.smart.c"));
    sendAndRun(node, [{ sender: USER, amount: ACTIVATION, messageHex: messageHex(OP.START, 0) }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    assert.equal(readArray(node, "shared", 1), 200n);
    const outs = contractTxs(node);
    assert.equal(outs.length, 1);
    assert.equal(outs[0].recipient, USER);
    assert.equal(outs[0].messageArr[0], 2n);
});

test("approval waits, then owner approval pays the starter", () => {
    const node = loadContract(source("examples/approval.smart.c"));
    sendAndRun(node, [{
        sender: USER,
        amount: ACTIVATION + 100000000n,
        messageHex: messageHex(OP.START, 0),
    }]);
    assert.equal(readVar(node, "status"), ST.WAITING);
    assert.equal(readVar(node, "currentNode"), 2n);
    assert.equal(contractTxs(node).length, 0);

    sendAndRun(node, [{
        sender: CREATOR,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SIGNAL, ACT.APPROVED),
    }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    assert.equal(readVar(node, "steps"), 4n);
    const outs = contractTxs(node);
    assert.equal(outs.length, 1);
    assert.equal(outs[0].recipient, USER);
    assert.equal(outs[0].amount, 25000000n);
    assert.equal(outs[0].messageArr[0], 1n);
});

test("owner rejection notifies the starter and sends no payout", () => {
    const node = loadContract(source("examples/approval.smart.c"));
    sendAndRun(node, [{
        sender: USER,
        amount: ACTIVATION + 100000000n,
        messageHex: messageHex(OP.START, 0),
    }]);
    sendAndRun(node, [{
        sender: CREATOR,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SIGNAL, ACT.REJECTED),
    }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    const outs = contractTxs(node);
    assert.equal(outs.length, 1);
    assert.equal(outs[0].recipient, USER);
    assert.equal(outs[0].amount, 0n);
    assert.equal(outs[0].messageArr[0], 2n);
});

test("underpayment follows the fail path", () => {
    const node = loadContract(source("examples/approval.smart.c"));
    sendAndRun(node, [{
        sender: USER,
        amount: ACTIVATION + 1n,
        messageHex: messageHex(OP.START, 0),
    }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    assert.equal(readVar(node, "steps"), 2n);
    const outs = contractTxs(node);
    assert.equal(outs.length, 1);
    assert.equal(outs[0].amount, 0n);
    assert.equal(outs[0].messageArr[0], 2n);
});

test("a stranger cannot approve a waiting run", () => {
    const node = loadContract(source("examples/approval.smart.c"));
    sendAndRun(node, [{
        sender: USER,
        amount: ACTIVATION + 100000000n,
        messageHex: messageHex(OP.START, 0),
    }]);
    sendAndRun(node, [{
        sender: STRANGER,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SIGNAL, ACT.APPROVED),
    }]);
    assert.equal(readVar(node, "status"), ST.WAITING);
    assert.equal(readVar(node, "steps"), 2n);
    assert.equal(contractTxs(node).length, 0);
});

test("a cycle stops at max steps", () => {
    const node = loadContract(source("examples/cycle.smart.c"));
    sendAndRun(node, [{ sender: USER, amount: ACTIVATION, messageHex: messageHex(OP.START, 0) }]);
    assert.equal(readVar(node, "status"), ST.MAX_STEPS);
    assert.equal(readVar(node, "steps"), 3n);
    assert.equal(readArray(node, "shared", 2), 3n);
});

test("owner configuration loads the approval graph, and a stranger cannot rewrite it", () => {
    const node = loadContract(source("src/flowmatic.smart.c"));
    const config = JSON.parse(source("examples/approval.config.json"));
    const opCode = {
        SET_NODE: OP.SET_NODE,
        SET_NODE2: OP.SET_NODE2,
        SET_EDGE: OP.SET_EDGE,
        SET_START: OP.SET_START,
        SET_LIMITS: OP.SET_LIMITS,
        LOCK: OP.LOCK,
    };

    sendAndRun(node, [{
        sender: STRANGER,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SET_NODE, 1, 1, 0),
    }]);
    assert.equal(readVar(node, "nodeCount"), 0n);

    for (const tx of config.configTx) {
        const [a = 0, b = 0, c = 0] = tx.args;
        sendAndRun(node, [{
            sender: CREATOR,
            amount: ACTIVATION,
            messageHex: messageHex(opCode[tx.op], a, b, c),
        }]);
    }
    assert.equal(readVar(node, "configLocked"), 1n);
    assert.equal(readVar(node, "nodeCount"), 5n);
    assert.equal(readVar(node, "startNode"), 1n);

    sendAndRun(node, [{
        sender: STRANGER,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SET_START, 2),
    }]);
    assert.equal(readVar(node, "startNode"), 1n);

    sendAndRun(node, [{
        sender: CREATOR,
        amount: ACTIVATION + 100000000n,
        messageHex: messageHex(OP.START, 0),
    }]);
    assert.equal(readVar(node, "status"), ST.WAITING);

    sendAndRun(node, [{
        sender: CREATOR,
        amount: ACTIVATION,
        messageHex: messageHex(OP.SIGNAL, ACT.APPROVED),
    }]);
    assert.equal(readVar(node, "status"), ST.DONE);
    const payout = contractTxs(node).find((tx) => tx.amount === 25000000n);
    assert.ok(payout);
    assert.equal(payout.recipient, CREATOR);
    assert.equal(payout.sender, CONTRACT);
});
