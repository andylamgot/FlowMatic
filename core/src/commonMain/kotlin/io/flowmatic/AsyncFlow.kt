package io.flowmatic

import io.flowmatic.runtime.RetrySlot
import io.flowmatic.runtime.RunContext
import io.flowmatic.runtime.Runtime
import io.flowmatic.runtime.platformContextElements
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeout

open class AsyncFlow(
    start: BaseNode? = null,
    limits: RunLimits = RunLimits.Default,
) : Flow(start, limits) {
    open suspend fun prepAsync(shared: SharedStore): Any? = prep(shared)

    open suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        post(shared, prepRes, execRes)

    internal open suspend fun orchestrateAsync(
        shared: SharedStore,
        params: Map<String, Any?>? = null,
    ): String? {
        val start = startNode ?: throw FlowConfigurationException("Flow has no start node")
        val merged = params ?: this.params
        var curr: BaseNode? = start
        var lastAction: String? = null
        val run = Runtime.currentRun()
        while (curr != null) {
            run.recordStep()
            curr.setParams(merged)
            lastAction = runNodeAsync(curr, shared)
            curr = getNextNode(curr, lastAction)
        }
        return lastAction
    }

    internal open suspend fun runInternalAsync(shared: SharedStore): String? {
        val prepRes = prepAsync(shared)
        val orchRes = orchestrateAsync(shared)
        return postAsync(shared, prepRes, orchRes)
    }

    suspend fun runAsync(shared: SharedStore): String? = runAsync(shared, limits)

    suspend fun runAsync(shared: SharedStore, limits: RunLimits): String? {
        val existing = Runtime.currentRunOrNull()
        if (existing != null) {
            return runInternalAsync(shared)
        }
        val context = RunContext(limits)
        return try {
            withTimeout(limits.timeout) {
                val retry = RetrySlot(0)
                withContext(context + retry + platformContextElements(context, retry)) {
                    io.flowmatic.runtime.PlatformContext.setRun(context)
                    io.flowmatic.runtime.PlatformContext.setRetry(retry)
                    seedRunParams()
                    runInternalAsync(shared)
                }
            }
        } catch (timeout: TimeoutCancellationException) {
            throw FlowTimeoutException("Flow exceeded timeout of ${limits.timeout}")
        }
    }

    override fun runInternal(shared: SharedStore): String? {
        throw FlowConfigurationException("Use runAsync for AsyncFlow")
    }

    override fun run(shared: SharedStore): String? {
        throw FlowConfigurationException("Use runAsync for AsyncFlow")
    }
}

internal suspend fun runNodeAsync(node: BaseNode, shared: SharedStore): String? = when (node) {
    is AsyncFlow -> node.runInternalAsync(shared)
    is AsyncNode -> node.runInternalAsync(shared)
    else -> node.runInternal(shared)
}

open class AsyncBatchFlow(
    start: BaseNode? = null,
    limits: RunLimits = RunLimits.Default,
) : AsyncFlow(start, limits) {
    override suspend fun runInternalAsync(shared: SharedStore): String? {
        val prepRes = prepAsync(shared)
        val batches = asParamBatches(prepRes)
        for (batchParams in batches) {
            val merged = params.toMutableMap()
            merged.putAll(batchParams)
            orchestrateAsync(shared, merged)
        }
        return postAsync(shared, prepRes, null)
    }
}

open class AsyncParallelBatchFlow(
    start: BaseNode? = null,
    limits: RunLimits = RunLimits.Default,
) : AsyncFlow(start, limits) {
    override suspend fun runInternalAsync(shared: SharedStore): String? = coroutineScope {
        val prepRes = prepAsync(shared)
        val batches = asParamBatches(prepRes)
        batches.map { batchParams ->
            async {
                val merged = params.toMutableMap()
                merged.putAll(batchParams)
                orchestrateAsync(shared, merged)
            }
        }.awaitAll()
        postAsync(shared, prepRes, null)
    }
}
