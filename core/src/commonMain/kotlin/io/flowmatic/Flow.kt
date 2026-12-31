package io.flowmatic

import io.flowmatic.runtime.RunContext
import io.flowmatic.runtime.Runtime

/**
 * Orchestrates a graph of nodes using action-based successors.
 *
 * A [Flow] is itself a node, so flows can be nested. Guardrails apply to the
 * outermost run and are inherited by nested flows.
 */
open class Flow(
    start: BaseNode? = null,
    var limits: RunLimits = RunLimits.Default,
) : BaseNode() {
    var startNode: BaseNode? = start
        private set

    fun start(start: BaseNode): BaseNode {
        startNode = start
        return start
    }

    fun getNextNode(curr: BaseNode, action: String?): BaseNode? {
        val key = action ?: "default"
        return curr.successors[key]
    }

    internal open fun orchestrate(shared: SharedStore, params: Map<String, Any?>? = null): String? {
        val start = startNode ?: throw FlowConfigurationException("Flow has no start node")
        val merged = params ?: this.params
        var curr: BaseNode? = start
        var lastAction: String? = null
        val run = Runtime.currentRun()
        while (curr != null) {
            run.recordStep()
            curr.setParams(merged)
            lastAction = curr.runInternal(shared)
            curr = getNextNode(curr, lastAction)
        }
        return lastAction
    }

    override fun runInternal(shared: SharedStore): String? {
        val prepRes = prep(shared)
        val orchRes = orchestrate(shared)
        return post(shared, prepRes, orchRes)
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        execRes as? String

    override fun run(shared: SharedStore): String? = run(shared, limits)

    fun run(shared: SharedStore, limits: RunLimits): String? {
        val existing = Runtime.currentRunOrNull()
        if (existing != null) {
            return runInternal(shared)
        }
        val context = RunContext(limits)
        return Runtime.withRun(context) {
            seedRunParams()
            runInternal(shared)
        }
    }
}
