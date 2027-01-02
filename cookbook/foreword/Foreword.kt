package io.flowmatic.cookbook.foreword

import io.flowmatic.AsyncNode
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.LlmClient
import io.flowmatic.cookbook.defaultLlm
import io.flowmatic.cookbook.llmMode
import io.flowmatic.workflow.NodeRegistry
import io.flowmatic.workflow.WorkflowCompiler
import java.nio.file.Path
import kotlin.io.path.readText
import kotlinx.coroutines.runBlocking

class PlannerNode(private val llm: LlmClient) : AsyncNode() {
    override suspend fun prepAsync(shared: SharedStore): Any? = shared["brief"] as String

    override suspend fun execAsync(prepRes: Any?): Any? = llm.complete(
        system = "[task:fw-plan] Plan a Signum dApp or content draft from the brief.",
        user = "Brief: ${prepRes as String}",
    )

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["plan"] = execRes
        return "planned"
    }
}

class BuilderNode(private val llm: LlmClient) : AsyncNode() {
    override suspend fun prepAsync(shared: SharedStore): Any? = shared

    override suspend fun execAsync(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:fw-build] Draft the dApp or content. Do not deploy.",
            user = "Brief: ${shared["brief"]}\nPlan: ${shared["plan"]}",
        )
    }

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["draft"] = execRes
        return "built"
    }
}

class ReviewerNode(private val llm: LlmClient) : AsyncNode() {
    override suspend fun prepAsync(shared: SharedStore): Any? = shared["draft"] as String

    override suspend fun execAsync(prepRes: Any?): Any? = llm.complete(
        system = "[task:fw-review] Reply accept or revise.",
        user = "Draft: ${prepRes as String}",
    )

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val verdict = (execRes as String).trim().lowercase()
        shared["review"] = verdict
        return if (verdict == "accept") "accept" else "revise"
    }
}

fun resolveWorkflowPath(): Path {
    val candidates = listOf(
        Path.of("workflow.json"),
        Path.of("cookbook/foreword/workflow.json"),
    )
    return candidates.firstOrNull { java.nio.file.Files.isRegularFile(it) } ?: Path.of("workflow.json")
}

fun forewordRegistry(llm: LlmClient = defaultLlm()): NodeRegistry = NodeRegistry()
    .register("Planner") { PlannerNode(llm) }
    .register("Builder") { BuilderNode(llm) }
    .register("Reviewer") { ReviewerNode(llm) }

suspend fun runForeword(
    brief: String = "Launch a small Signum dApp that lists a community contribution board.",
    definition: String = resolveWorkflowPath().readText(),
    llm: LlmClient = defaultLlm(),
): Map<String, Any?> {
    val compiled = WorkflowCompiler(forewordRegistry(llm)).compile(definition)
    val shared = mutableMapOf<String, Any?>("brief" to brief)
    compiled.flow.runAsync(shared, compiled.limits)
    return shared
}

fun main() = runBlocking {
    val shared = runForeword()
    println("mode=${llmMode()}")
    println("plan=${shared["plan"]}")
    println("draft=${shared["draft"]}")
    println("review=${shared["review"]}")
}
