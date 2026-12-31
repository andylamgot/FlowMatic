package io.flowmatic.runtime

import kotlin.coroutines.CoroutineContext

internal expect object PlatformContext {
    fun getRun(): RunContext?
    fun setRun(value: RunContext?)
    fun getRetry(): RetrySlot?
    fun setRetry(value: RetrySlot?)
}

internal expect fun blockingSleep(millis: Long)

internal expect fun currentTimeMillis(): Long

/**
 * Platform coroutine elements that keep [RunContext] and [RetrySlot] visible
 * to non-suspend node methods across dispatcher hops and JS interleaving.
 */
internal expect suspend fun platformContextElements(
    run: RunContext?,
    retry: RetrySlot?,
): CoroutineContext
