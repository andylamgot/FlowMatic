/** Node ESM loader: smartc-signum-compiler 2.3.0 omits `.js` on relative imports. */
export async function resolve(specifier, context, nextResolve) {
    try {
        return await nextResolve(specifier, context);
    } catch (err) {
        const relative = specifier.startsWith("./") || specifier.startsWith("../");
        const bare = !specifier.endsWith(".js") && !specifier.endsWith(".json") && !specifier.endsWith(".node");
        if (relative && bare) {
            return nextResolve(`${specifier}.js`, context);
        }
        throw err;
    }
}
