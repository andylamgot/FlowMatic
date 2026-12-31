package io.flowmatic.workflow

import io.flowmatic.BaseNode
import io.flowmatic.WorkflowCompileException
import kotlinx.serialization.json.JsonObject

fun interface NodeFactory {
    fun create(spec: JsonObject): BaseNode
}

/**
 * Pluggable type registry used by [WorkflowCompiler].
 * Register application node types before compiling a JSON workflow.
 */
class NodeRegistry {
    private val factories = linkedMapOf<String, NodeFactory>()

    fun register(type: String, factory: NodeFactory): NodeRegistry {
        require(type.isNotBlank()) { "node type must not be blank" }
        factories[type] = factory
        return this
    }

    fun register(type: String, factory: (JsonObject) -> BaseNode): NodeRegistry =
        register(type, NodeFactory(factory))

    fun contains(type: String): Boolean = factories.containsKey(type)

    fun types(): Set<String> = factories.keys.toSet()

    fun create(type: String, spec: JsonObject): BaseNode {
        val factory = factories[type]
            ?: throw WorkflowCompileException(
                "Unknown node type '$type'. Registered types: ${factories.keys.sorted()}",
            )
        return factory.create(spec)
    }
}
