package io.flowmatic.examples

import io.flowmatic.AsyncNode
import io.flowmatic.SharedStore
import io.flowmatic.workflow.NodeRegistry
import io.flowmatic.workflow.WorkflowCompiler
import kotlinx.serialization.json.jsonPrimitive

const val SAMPLE_WORKFLOW = """
{"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
"""

class ExampleCloudLlm(private val model: String) : AsyncNode() {
    override suspend fun execAsync(prepRes: Any?): Any? {
        val shared = prepRes as SharedStore
        return if (shared["force_fail"] == true) {
            "FAIL"
        } else {
            shared["answer"] = "cloud:$model:${shared["prompt"]}"
            "SUCCESS"
        }
    }

    override suspend fun prepAsync(shared: SharedStore): Any? = shared

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        execRes as String
}

class ExampleLocalLlm : AsyncNode() {
    override suspend fun prepAsync(shared: SharedStore): Any? = shared

    override suspend fun execAsync(prepRes: Any?): Any? {
        val shared = prepRes as SharedStore
        shared["answer"] = "local:${shared["prompt"]}"
        return "SUCCESS"
    }

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        execRes as String
}

fun exampleRegistry(): NodeRegistry = NodeRegistry()
    .register("CloudLLM") { spec ->
        ExampleCloudLlm(spec["model"]?.jsonPrimitive?.content ?: "gpt-4o")
    }
    .register("LocalLLM") { ExampleLocalLlm() }

suspend fun runJsonWorkflow(forceFail: Boolean): Map<String, Any?> {
    val compiled = WorkflowCompiler(exampleRegistry()).compile(SAMPLE_WORKFLOW)
    val shared = mutableMapOf<String, Any?>("prompt" to "ping", "force_fail" to forceFail)
    compiled.flow.runAsync(shared)
    return shared
}
