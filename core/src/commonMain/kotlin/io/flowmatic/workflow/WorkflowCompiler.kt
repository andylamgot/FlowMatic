package io.flowmatic.workflow

import io.flowmatic.AsyncFlow
import io.flowmatic.BaseNode
import io.flowmatic.Flow
import io.flowmatic.RunLimits
import io.flowmatic.WorkflowCompileException
import kotlin.time.Duration.Companion.milliseconds
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.intOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.longOrNull

data class CompiledWorkflow(
    val flow: AsyncFlow,
    val nodes: Map<String, BaseNode>,
    val startNodeId: String,
    val limits: RunLimits,
)

/**
 * Builds a runnable [AsyncFlow] from a JSON workflow definition.
 *
 * A null edge target ends the run for that action. Missing start nodes,
 * dangling edges, duplicate ids, and unknown types fail with a clear error.
 */
class WorkflowCompiler(
    private val registry: NodeRegistry,
    private val json: Json = Json { ignoreUnknownKeys = true },
) {
    fun compile(definition: String): CompiledWorkflow = compile(parse(definition))

    fun compile(definition: JsonObject): CompiledWorkflow {
        val startNodeId = definition.stringOrNull("start_node_id")
            ?: throw WorkflowCompileException("Workflow is missing start_node_id")

        val nodeSpecs = definition["nodes"]?.jsonArray
            ?: throw WorkflowCompileException("Workflow is missing nodes")
        if (nodeSpecs.isEmpty()) {
            throw WorkflowCompileException("Workflow has no nodes")
        }

        val nodes = linkedMapOf<String, BaseNode>()
        for (element in nodeSpecs) {
            val spec = element.jsonObject
            val id = spec.stringOrNull("id")
                ?: throw WorkflowCompileException("A node is missing id")
            val type = spec.stringOrNull("type")
                ?: throw WorkflowCompileException("Node '$id' is missing type")
            if (nodes.containsKey(id)) {
                throw WorkflowCompileException("Duplicate node id '$id'")
            }
            if (!registry.contains(type)) {
                throw WorkflowCompileException(
                    "Unknown node type '$type' for node '$id'. Registered types: ${registry.types().sorted()}",
                )
            }
            nodes[id] = registry.create(type, spec)
        }

        if (!nodes.containsKey(startNodeId)) {
            throw WorkflowCompileException("start_node_id '$startNodeId' does not match any node")
        }

        val edges = definition["edges"]?.jsonArray ?: emptyList()
        for (element in edges) {
            val edge = element.jsonObject
            val source = edge.stringOrNull("source")
                ?: throw WorkflowCompileException("An edge is missing source")
            val action = edge.stringOrNull("action") ?: "default"
            val sourceNode = nodes[source]
                ?: throw WorkflowCompileException("Edge source '$source' does not match any node")

            val targetElement = edge["target"]
            if (targetElement == null || targetElement is JsonNull) {
                // A null target ends the run for this action: leave the successor unset.
                continue
            }
            val target = targetElement.jsonPrimitive.contentOrNull
                ?: throw WorkflowCompileException("Edge from '$source' has an invalid target")
            val targetNode = nodes[target]
                ?: throw WorkflowCompileException(
                    "Dangling edge: '$source' --$action--> '$target' but '$target' is not a node",
                )
            sourceNode.next(targetNode, action)
        }

        val limits = readLimits(definition)
        val flow = AsyncFlow(start = nodes.getValue(startNodeId), limits = limits)
        return CompiledWorkflow(
            flow = flow,
            nodes = nodes,
            startNodeId = startNodeId,
            limits = limits,
        )
    }

    fun compileSync(definition: String): Flow {
        val compiled = compile(definition)
        return Flow(start = compiled.nodes.getValue(compiled.startNodeId), limits = compiled.limits).also { flow ->
            // Reuse the already wired start node; successors are already attached.
            flow.start(compiled.nodes.getValue(compiled.startNodeId))
        }
    }

    private fun parse(definition: String): JsonObject = try {
        json.parseToJsonElement(definition).jsonObject
    } catch (exc: Exception) {
        throw WorkflowCompileException("Workflow JSON is invalid: ${exc.message}")
    }

    private fun readLimits(definition: JsonObject): RunLimits {
        val timeoutMs = definition["timeout_ms"]?.jsonPrimitive?.longOrNull
        val maxSteps = definition["max_steps"]?.jsonPrimitive?.intOrNull
        val defaults = RunLimits.Default
        return RunLimits(
            timeout = timeoutMs?.milliseconds ?: defaults.timeout,
            maxSteps = maxSteps ?: defaults.maxSteps,
        )
    }
}

internal fun JsonObject.stringOrNull(key: String): String? {
    val value = this[key] ?: return null
    if (value is JsonNull) return null
    return (value as? JsonPrimitive)?.contentOrNull
}
