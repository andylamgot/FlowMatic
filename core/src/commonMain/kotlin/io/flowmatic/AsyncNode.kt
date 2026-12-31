package io.flowmatic

import io.flowmatic.runtime.RetrySlot
import io.flowmatic.runtime.RunContext
import io.flowmatic.runtime.Runtime
import io.flowmatic.runtime.platformContextElements
import kotlin.time.Duration
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext

/**
 * Coroutine-based node. Must be driven by [AsyncFlow.runAsync] or [runAsync].
 */
open class AsyncNode(
    maxRetries: Int = 1,
    wait: Duration = Duration.ZERO,
) : Node(maxRetries, wait) {
    open suspend fun prepAsync(shared: SharedStore): Any? = prep(shared)

    open suspend fun execAsync(prepRes: Any?): Any? = exec(prepRes)

    open suspend fun execFallbackAsync(prepRes: Any?, exc: Throwable): Any? =
        execFallback(prepRes, exc)

    open suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        post(shared, prepRes, execRes)

    internal open suspend fun execInternalAsync(prepRes: Any?): Any? {
        var lastError: Throwable? = null
        for (attempt in 0 until maxRetries) {
            Runtime.setRetry(attempt)
            try {
                return execAsync(prepRes)
            } catch (exc: Throwable) {
                lastError = exc
                if (attempt == maxRetries - 1) {
                    return execFallbackAsync(prepRes, exc)
                }
                if (wait > Duration.ZERO) {
                    delay(wait)
                }
            }
        }
        throw lastError ?: FlowmaticException("execAsync failed without an exception")
    }

    internal open suspend fun runInternalAsync(shared: SharedStore): String? {
        val prepRes = prepAsync(shared)
        val execRes = execInternalAsync(prepRes)
        return postAsync(shared, prepRes, execRes)
    }

    suspend fun runAsync(shared: SharedStore): String? {
        if (Runtime.currentRunOrNull() != null) {
            return runInternalAsync(shared)
        }
        val context = RunContext(RunLimits.Default)
        val retry = RetrySlot(0)
        return withContext(context + retry + platformContextElements(context, retry)) {
            io.flowmatic.runtime.PlatformContext.setRun(context)
            io.flowmatic.runtime.PlatformContext.setRetry(retry)
            runInternalAsync(shared)
        }
    }

    override fun runInternal(shared: SharedStore): String? {
        throw FlowConfigurationException("Use runAsync for AsyncNode")
    }

    override fun run(shared: SharedStore): String? {
        throw FlowConfigurationException("Use runAsync for AsyncNode")
    }
}

internal suspend fun <T> withFreshRetryAsync(block: suspend () -> T): T {
    val slot = RetrySlot(0)
    return withContext(slot + platformContextElements(null, slot)) {
        io.flowmatic.runtime.PlatformContext.setRetry(slot)
        block()
    }
}
