import { SimNode } from "smartc-signum-simulator";
import { compileSource } from "./smartc-api.mjs";

/** SC-Simulator 3.1.0 expects capitalized stack-page directives. */
export function simulatorAssembly(assembly) {
    return assembly
        .replace(/\^program userStackPages /g, "^program UserStackPages ")
        .replace(/\^program codeStackPages /g, "^program CodeStackPages ");
}

export const CREATOR = 555n;
export const CONTRACT = 999n;
export const USER = 1001n;
export const STRANGER = 1002n;
export const ACTIVATION = 200000000n; // 2 SIGNA in NQT, matches the examples

export const OP = {
    START: 1n,
    STEP: 2n,
    SIGNAL: 3n,
    SET_NODE: 10n,
    SET_NODE2: 11n,
    SET_EDGE: 12n,
    SET_START: 13n,
    SET_LIMITS: 14n,
    LOCK: 15n,
    RESET: 16n,
};

export const ACT = {
    DEFAULT: 0n,
    SUCCESS: 1n,
    FAIL: 2n,
    APPROVED: 3n,
    REJECTED: 4n,
    RETRY: 5n,
};

export const ST = {
    IDLE: 0n,
    RUNNING: 1n,
    WAITING: 2n,
    DONE: 3n,
    FAILED: 4n,
    MAX_STEPS: 5n,
    TIMEOUT: 6n,
};

export function longHex(value) {
    let x = BigInt(value);
    if (x < 0n) {
        x += 1n << 64n;
    }
    let hex = "";
    for (let i = 0; i < 8; i++) {
        hex += Number(x & 0xffn).toString(16).padStart(2, "0");
        x >>= 8n;
    }
    return hex;
}

export function messageHex(op, a = 0, b = 0, c = 0) {
    return longHex(op) + longHex(a) + longHex(b) + longHex(c);
}

export function loadContract(source, creator = CREATOR, contract = CONTRACT) {
    const compiled = compileSource(source);
    const node = new SimNode();
    const deployed = node.Blockchain.deployContract({
        contractID: contract,
        creatorID: creator,
        dataPages: compiled.machine.DataPages,
        codeStackPages: compiled.machine.CodeStackPages,
        userStackPages: compiled.machine.UserStackPages,
        codeHashId: BigInt(compiled.machine.MachineCodeHashId),
        asmSourceCode: simulatorAssembly(compiled.assembly),
        cSourceCode: source,
    });
    node.Simulator.setCurrentSlotContract(deployed.contract);
    node.compiled = compiled;
    return node;
}

export function memoryMap(node) {
    const dump = node.Simulator.dumpCurrentContractData();
    const values = {};
    for (const entry of dump.Memory) {
        values[entry.varName] = entry.value;
    }
    return { dump, values };
}

export function readVar(node, name) {
    const { values } = memoryMap(node);
    if (!(name in values)) {
        throw new Error(`Variable '${name}' not in contract memory. Have: ${Object.keys(values).join(", ")}`);
    }
    return values[name];
}

export function readArray(node, name, index) {
    const candidates = [`${name}[${index}]`, `${name}_${index}`, `${name}${index}`];
    const { values } = memoryMap(node);
    for (const key of candidates) {
        if (key in values) {
            return values[key];
        }
    }
    // SmartC arrays often appear as name[index] in assembly memory maps.
    const found = Object.keys(values).filter((key) => key.startsWith(name));
    throw new Error(`Array '${name}[${index}]' not found. Matching keys: ${found.join(", ")}`);
}

export function sendAndRun(node, txs) {
    const height = node.Blockchain.getCurrentBlock();
    const payload = txs.map((tx) => ({
        sender: String(tx.sender),
        recipient: String(tx.recipient ?? CONTRACT),
        amount: String(tx.amount ?? ACTIVATION),
        blockheight: height,
        messageHex: tx.messageHex,
        tokens: tx.tokens,
    }));
    const parsed = node.setScenario(JSON.stringify(payload));
    if (parsed.errorCode) {
        throw new Error(parsed.errorDescription);
    }
    node.forgeBlock();
    const status = node.Simulator.runSlotContract();
    const fee = node.Simulator.dumpCurrentContractData().executionFee;
    // Contract sends are enqueued until the next forge. Clear the scenario so
    // that flush does not replay the same incoming transactions.
    node.setScenario("[]");
    node.forgeBlock();
    return { status, fee };
}

export function contractTxs(node) {
    return node.Blockchain.transactions.filter((tx) => tx.sender === CONTRACT);
}
