#!/usr/bin/env node
/**
 * Convert a Flowmatic JSON workflow into a SmartC contract and owner
 * configuration transactions for the runtime template.
 *
 * Usage:
 *   node tools/json-to-smartc.mjs examples/approval.json [--out examples/approval.smart.c]
 */
import { readFileSync, writeFileSync } from "node:fs";
import { basename, resolve } from "node:path";

const TYPE_CODES = {
    Nop: 1,
    Store: 2,
    Add: 3,
    CheckGe: 4,
    CheckAmount: 5,
    CheckSender: 6,
    SendSigna: 7,
    SendToken: 8,
    Emit: 9,
    Wait: 10,
    Batch: 11,
    User: 100,
};

const ACTION_CODES = {
    default: 0,
    SUCCESS: 1,
    FAIL: 2,
    APPROVED: 3,
    REJECTED: 4,
    RETRY: 5,
};

const MAX_NODES = 8;
const MAX_EDGES = 16;

function fail(message) {
    throw new Error(message);
}

function actionCode(name, extra) {
    if (name == null || name === "") {
        return 0;
    }
    if (Object.prototype.hasOwnProperty.call(ACTION_CODES, name)) {
        return ACTION_CODES[name];
    }
    if (Object.prototype.hasOwnProperty.call(extra, name)) {
        return extra[name];
    }
    const next = 10 + Object.keys(extra).length;
    extra[name] = next;
    return next;
}

function asLong(value, fallback = 0) {
    if (value == null || value === "") {
        return fallback;
    }
    if (typeof value === "number") {
        return value;
    }
    if (typeof value === "string" && /^-?\d+$/.test(value)) {
        return Number(value);
    }
    fail(`Expected a long integer, got ${JSON.stringify(value)}`);
}

export function convertWorkflow(definition, runtimeSource) {
    if (!definition || typeof definition !== "object") {
        fail("Workflow JSON is invalid");
    }
    const startId = definition.start_node_id;
    if (!startId) {
        fail("Workflow is missing start_node_id");
    }
    const nodes = definition.nodes;
    if (!Array.isArray(nodes) || nodes.length === 0) {
        fail("Workflow has no nodes");
    }
    if (nodes.length > MAX_NODES) {
        fail(`SmartC Flowmatic supports at most ${MAX_NODES} nodes`);
    }

    const idToIndex = new Map();
    nodes.forEach((node, i) => {
        if (!node?.id) {
            fail("A node is missing id");
        }
        if (!node?.type) {
            fail(`Node '${node.id}' is missing type`);
        }
        if (!TYPE_CODES[node.type]) {
            fail(
                `Unknown SmartC node type '${node.type}' for node '${node.id}'. Supported: ${Object.keys(TYPE_CODES).join(", ")}`,
            );
        }
        if (idToIndex.has(node.id)) {
            fail(`Duplicate node id '${node.id}'`);
        }
        idToIndex.set(node.id, i + 1);
    });
    if (!idToIndex.has(startId)) {
        fail(`start_node_id '${startId}' does not match any node`);
    }

    const extraActions = {};
    const edges = Array.isArray(definition.edges) ? definition.edges : [];
    if (edges.length > MAX_EDGES) {
        fail(`SmartC Flowmatic supports at most ${MAX_EDGES} edges`);
    }
    const bakedEdges = edges.map((edge) => {
        if (!edge?.source) {
            fail("An edge is missing source");
        }
        if (!idToIndex.has(edge.source)) {
            fail(`Edge source '${edge.source}' does not match any node`);
        }
        const action = actionCode(edge.action ?? "default", extraActions);
        let target = 0;
        if (edge.target != null) {
            if (!idToIndex.has(edge.target)) {
                fail(`Dangling edge: '${edge.source}' --> '${edge.target}'`);
            }
            target = idToIndex.get(edge.target);
        }
        return {
            source: idToIndex.get(edge.source),
            action,
            target,
        };
    });

    const maxSteps = asLong(definition.max_steps, 16);
    const maxStepsPerTx = asLong(definition.max_steps_per_tx, 4);
    const timeoutBlocks = asLong(definition.timeout_blocks, 1440);
    const allowPublicStart = definition.allow_public_start === false ? 0 : 1;
    const lock = definition.lock_config === false ? 0 : 1;
    const programName = String(definition.program_name || "FlowmaticWF").replace(/[^0-9A-Za-z]/g, "").slice(0, 30);
    if (!programName) {
        fail("program_name must contain letters or digits");
    }

    const lines = [];
    lines.push("// BAKED_GRAPH_BEGIN");
    // Runtime assignments, not `const`. SmartC clears declared scalars at
    // startup, and SC-Simulator applies `^const` only during the deploy scan,
    // so a later CLR would wipe scalar const values before the first tx.
    lines.push(`startNode = ${idToIndex.get(startId)};`);
    lines.push(`nodeCount = ${nodes.length};`);
    lines.push(`edgeCount = ${bakedEdges.length};`);
    lines.push(`maxSteps = ${maxSteps};`);
    lines.push(`maxStepsPerTx = ${maxStepsPerTx};`);
    lines.push(`timeoutBlocks = ${timeoutBlocks};`);
    lines.push(`allowPublicStart = ${allowPublicStart};`);
    lines.push(`configLocked = ${lock};`);
    nodes.forEach((node, i) => {
        const retry = Math.max(1, asLong(node.max_retries, 1));
        lines.push(`nodeType[${i}] = ${TYPE_CODES[node.type]};`);
        lines.push(`nodeArg0[${i}] = ${asLong(node.arg0, 0)};`);
        lines.push(`nodeArg1[${i}] = ${asLong(node.arg1, 0)};`);
        lines.push(`nodeArg2[${i}] = ${asLong(node.arg2, 0)};`);
        lines.push(`nodeRetry[${i}] = ${retry};`);
    });
    bakedEdges.forEach((edge, i) => {
        lines.push(`edgeSrc[${i}] = ${edge.source};`);
        lines.push(`edgeAction[${i}] = ${edge.action};`);
        lines.push(`edgeTgt[${i}] = ${edge.target};`);
    });
    lines.push("// BAKED_GRAPH_END");

    let source = runtimeSource.replace(
        /\/\/ BAKED_GRAPH_BEGIN[\s\S]*\/\/ BAKED_GRAPH_END/,
        lines.join("\n"),
    );
    if (source === runtimeSource) {
        fail("Runtime template is missing the BAKED_GRAPH markers");
    }
    source = source.replace(/#program name .*/, `#program name ${programName}`);
    if (definition.activation_amount) {
        source = source.replace(
            /#program activationAmount .*/,
            `#program activationAmount ${definition.activation_amount}`,
        );
    }

    const configTx = [];
    configTx.push({ op: "SET_LIMITS", args: [maxSteps, maxStepsPerTx, timeoutBlocks] });
    nodes.forEach((node, i) => {
        configTx.push({
            op: "SET_NODE",
            args: [i + 1, TYPE_CODES[node.type], asLong(node.arg0, 0)],
        });
        configTx.push({
            op: "SET_NODE2",
            args: [i + 1, asLong(node.arg1, 0), asLong(node.arg2, 0)],
        });
    });
    bakedEdges.forEach((edge) => {
        configTx.push({ op: "SET_EDGE", args: [edge.source, edge.action, edge.target] });
    });
    configTx.push({ op: "SET_START", args: [idToIndex.get(startId)] });
    if (lock) {
        configTx.push({ op: "LOCK", args: [] });
    }

    return {
        source,
        startNode: idToIndex.get(startId),
        nodeIds: Object.fromEntries(idToIndex),
        actions: { ...ACTION_CODES, ...extraActions },
        configTx,
        limits: { maxSteps, maxStepsPerTx, timeoutBlocks },
    };
}

function parseArgs(argv) {
    const args = { input: null, out: null, configOut: null };
    for (let i = 0; i < argv.length; i++) {
        if (argv[i] === "--out") {
            args.out = argv[++i];
        } else if (argv[i] === "--config-out") {
            args.configOut = argv[++i];
        } else if (!args.input) {
            args.input = argv[i];
        }
    }
    return args;
}

const invokedDirectly = process.argv[1] && resolve(process.argv[1]) === resolve(new URL(import.meta.url).pathname);
if (invokedDirectly) {
    const args = parseArgs(process.argv.slice(2));
    if (!args.input) {
        console.error("Usage: node tools/json-to-smartc.mjs <workflow.json> [--out file.smart.c] [--config-out file.json]");
        process.exit(1);
    }
    const runtime = readFileSync(new URL("../src/flowmatic.smart.c", import.meta.url), "utf8");
    const definition = JSON.parse(readFileSync(args.input, "utf8"));
    const result = convertWorkflow(definition, runtime);
    if (args.out) {
        writeFileSync(args.out, result.source);
        console.log(`Wrote ${args.out}`);
    } else {
        process.stdout.write(result.source);
    }
    if (args.configOut) {
        writeFileSync(args.configOut, JSON.stringify({ configTx: result.configTx, actions: result.actions }, null, 2));
        console.log(`Wrote ${args.configOut}`);
    }
    if (!args.out) {
        console.error(`Converted ${basename(args.input)} start=${result.startNode}`);
    }
}
