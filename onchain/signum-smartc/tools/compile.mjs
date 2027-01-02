import { readdirSync, readFileSync, statSync } from "node:fs";
import { join, relative } from "node:path";
import { compileSource, instructionCount } from "./smartc-api.mjs";

const root = new URL("..", import.meta.url).pathname;

function walk(dir, acc = []) {
    for (const name of readdirSync(dir)) {
        const path = join(dir, name);
        if (statSync(path).isDirectory()) {
            walk(path, acc);
        } else if (name.endsWith(".smart.c")) {
            acc.push(path);
        }
    }
    return acc;
}

const files = walk(root).sort();
if (files.length === 0) {
    console.error("No .smart.c contracts found");
    process.exit(1);
}

let failed = 0;
for (const file of files) {
    const rel = relative(root, file);
    try {
        const result = compileSource(readFileSync(file, "utf8"));
        const m = result.machine;
        console.log(
            [
                rel,
                `compiler=${result.compilerVersion}`,
                `codePages=${m.CodePages}`,
                `dataPages=${m.DataPages}`,
                `codeStack=${m.CodeStackPages}`,
                `userStack=${m.UserStackPages}`,
                `bytes=${result.codeBytes}`,
                `instructions=${instructionCount(result.assembly)}`,
                `minFeeNQT=${m.MinimumFeeNQT}`,
                `hash=${m.MachineCodeHashId}`,
            ].join(" "),
        );
        if (result.codeBytes > 10240) {
            console.error(`  code size ${result.codeBytes} exceeds 10240`);
            failed += 1;
        }
        if (m.Warnings) {
            console.log(m.Warnings);
        }
    } catch (err) {
        failed += 1;
        console.error(`FAIL ${rel}: ${err.message}`);
    }
}

if (failed > 0) {
    process.exit(1);
}
