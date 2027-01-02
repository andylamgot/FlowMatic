import { SmartC } from "smartc-signum-compiler";

export function compileSource(sourceCode) {
    const compiler = new SmartC({ language: "C", sourceCode });
    compiler.compile();
    const machine = compiler.getMachineCode();
    return {
        compilerVersion: compiler.getCompilerVersion(),
        assembly: compiler.getAssemblyCode(),
        machine,
        codeBytes: machine.ByteCode.length / 2,
    };
}

export function instructionCount(assembly) {
    return assembly
        .split("\n")
        .map((line) => line.trim())
        .filter((line) => line.length > 0 && !line.startsWith("//") && !line.startsWith("^")).length;
}
