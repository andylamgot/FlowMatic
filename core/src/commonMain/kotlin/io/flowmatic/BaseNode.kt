package io.flowmatic

import io.flowmatic.runtime.Runtime

/**
 * Shared graph wiring for every node and flow.
 *
 * Successors are part of the compiled graph. Params are stored per run so
 * concurrent tenants can share the same node instances safely.
 */
abstract class BaseNode {
    internal val successors: MutableMap<String, BaseNode> = linkedMapOf()

    val params: Params
        get() = Runtime.currentRunOrNull()?.paramsOf(this) ?: localParams

    internal var localParams: Params = mutableMapOf()

    internal fun seedRunParams() {
        Runtime.currentRun().setParams(this, localParams)
    }

    open fun setParams(params: Map<String, Any?>?) {
        val copied = copyParams(params)
        val run = Runtime.currentRunOrNull()
        if (run != null) {
            run.setParams(this, copied)
        } else {
            localParams = copied
        }
    }

    fun next(node: BaseNode, action: String = "default"): BaseNode {
        successors[action] = node
        return node
    }

    infix fun then(node: BaseNode): BaseNode = next(node)

    operator fun minus(action: String): ConditionalTransition = ConditionalTransition(this, action)

    open fun prep(shared: SharedStore): Any? = null

    open fun exec(prepRes: Any?): Any? = null

    open fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? = null

    internal open fun execInternal(prepRes: Any?): Any? = exec(prepRes)

    internal open fun runInternal(shared: SharedStore): String? {
        val prepRes = prep(shared)
        val execRes = execInternal(prepRes)
        return post(shared, prepRes, execRes)
    }

    /**
     * Run this node alone. Successors are not followed; wrap the node in a [Flow].
     */
    open fun run(shared: SharedStore): String? = runInternal(shared)
}

class ConditionalTransition(
    internal val src: BaseNode,
    internal val action: String,
) {
    infix fun then(tgt: BaseNode): BaseNode = src.next(tgt, action)
}
