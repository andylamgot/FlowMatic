package io.flowmatic.runtime

import io.flowmatic.BaseNode
import io.flowmatic.FlowTimeoutException
import io.flowmatic.MaxStepsExceededException
import io.flowmatic.Params
import io.flowmatic.RunLimits
import io.flowmatic.copyParams
import kotlin.coroutines.AbstractCoroutineContextElement
import kotlin.coroutines.CoroutineContext

internal class RetrySlot(var value: Int = 0) :
    AbstractCoroutineContextElement(Key) {
    companion object Key : CoroutineContext.Key<RetrySlot>
}

/**
 * Mutable state for one flow execution. Node params and retry counters live
 * here so a compiled graph can be reused by concurrent tenants.
 */
internal class RunContext(
    val limits: RunLimits,
    private val startedAtMs: Long = currentTimeMillis(),
) : AbstractCoroutineContextElement(Key) {
    companion object Key : CoroutineContext.Key<RunContext>

    private val paramsByNode = mutableMapOf<BaseNode, Params>()
    var steps: Int = 0
        private set

    fun paramsOf(node: BaseNode): Params = paramsByNode.getOrPut(node) { mutableMapOf() }

    fun setParams(node: BaseNode, params: Map<String, Any?>?) {
        paramsByNode[node] = copyParams(params)
    }

    fun recordStep() {
        steps += 1
        if (steps > limits.maxSteps) {
            throw MaxStepsExceededException(
                "Flow exceeded maxSteps=${limits.maxSteps}; a cyclic or runaway graph was stopped",
            )
        }
        val elapsed = currentTimeMillis() - startedAtMs
        if (elapsed > limits.timeout.inWholeMilliseconds) {
            throw FlowTimeoutException(
                "Flow exceeded timeout of ${limits.timeout} after ${elapsed}ms",
            )
        }
    }
}

internal object Runtime {
    fun currentRun(): RunContext =
        PlatformContext.getRun()
            ?: error("No Flowmatic run is active; params and curRetry are only valid during run()")

    fun currentRunOrNull(): RunContext? = PlatformContext.getRun()

    fun currentRetry(): Int = PlatformContext.getRetry()?.value ?: 0

    fun setRetry(value: Int) {
        val slot = PlatformContext.getRetry()
        if (slot != null) {
            slot.value = value
        } else {
            PlatformContext.setRetry(RetrySlot(value))
        }
    }

    inline fun <T> withRun(context: RunContext, block: () -> T): T {
        val previousRun = PlatformContext.getRun()
        val previousRetry = PlatformContext.getRetry()
        PlatformContext.setRun(context)
        PlatformContext.setRetry(RetrySlot(0))
        return try {
            block()
        } finally {
            PlatformContext.setRun(previousRun)
            PlatformContext.setRetry(previousRetry)
        }
    }

    inline fun <T> withFreshRetry(block: () -> T): T {
        val previous = PlatformContext.getRetry()
        PlatformContext.setRetry(RetrySlot(0))
        return try {
            block()
        } finally {
            PlatformContext.setRetry(previous)
        }
    }
}
