package io.flowmatic

import io.flowmatic.runtime.Runtime
import io.flowmatic.runtime.blockingSleep
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds

/**
 * A node with retries, wait, and optional fallback.
 *
 * [maxRetries] is the total number of `exec` attempts (1 means no retry).
 * [wait] is the pause between failed attempts.
 */
open class Node(
    val maxRetries: Int = 1,
    val wait: Duration = Duration.ZERO,
) : BaseNode() {
    init {
        if (maxRetries < 1) {
            throw FlowConfigurationException("maxRetries must be >= 1")
        }
    }

    val curRetry: Int
        get() = Runtime.currentRetry()

    open fun execFallback(prepRes: Any?, exc: Throwable): Any? = throw exc

    override fun execInternal(prepRes: Any?): Any? {
        var lastError: Throwable? = null
        for (attempt in 0 until maxRetries) {
            Runtime.setRetry(attempt)
            try {
                return exec(prepRes)
            } catch (exc: Throwable) {
                lastError = exc
                if (attempt == maxRetries - 1) {
                    return execFallback(prepRes, exc)
                }
                if (wait > Duration.ZERO) {
                    blockingSleep(wait.inWholeMilliseconds)
                }
            }
        }
        throw lastError ?: FlowmaticException("exec failed without an exception")
    }
}

internal fun durationFromWaitSeconds(waitSeconds: Number): Duration =
    (waitSeconds.toDouble() * 1000.0).milliseconds
