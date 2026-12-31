plugins {
    kotlin("multiplatform")
    kotlin("plugin.serialization")
}

kotlin {
    js(IR) {
        nodejs()
        binaries.executable()
        useEsModules()
        generateTypeScriptDefinitions()
        compilerOptions {
            target.set("es2015")
            sourceMap.set(true)
        }
    }

    sourceSets {
        jsMain.dependencies {
            implementation(project(":core"))
            implementation("org.jetbrains.kotlinx:kotlinx-coroutines-core:1.10.2")
            implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.9.0")
        }
    }
}

val workerDistDir = layout.buildDirectory.dir("worker-dist")

tasks.register<Copy>("assembleWorker") {
    group = "cloudflare"
    description = "Compile the Kotlin/JS worker and emit a Wrangler-ready ES module."
    dependsOn("jsProductionExecutableCompileSync")
    from(layout.buildDirectory.dir("compileSync/js/main/productionExecutable/kotlin"))
    from(layout.buildDirectory.dir("js/packages/flowmatic-worker/kotlin"))
    into(workerDistDir)
    doLast {
        val dist = workerDistDir.get().asFile
        if (!dist.resolve("flowmatic-worker.mjs").isFile) {
            error("Compiled worker JS was not found in ${dist.absolutePath}: ${dist.list()?.joinToString()}")
        }

        val entry = dist.resolve("worker.mjs")
        entry.writeText(
            """
            |import { handleFetch } from "./flowmatic-worker.mjs";
            |
            |export default {
            |  async fetch(request, env, ctx) {
            |    return await handleFetch(request, env, ctx);
            |  },
            |};
            |
            """.trimMargin(),
        )
    }
}
