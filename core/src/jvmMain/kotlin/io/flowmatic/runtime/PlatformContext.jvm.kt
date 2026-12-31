package io.flowmatic.runtime

import kotlin.coroutines.AbstractCoroutineContextElement
import kotlin.coroutines.CoroutineContext
import kotlinx.coroutines.ThreadContextElement

internal actual object PlatformContext {
    private val runLocal = ThreadLocal<RunContext?>()
    private val retryLocal = ThreadLocal<RetrySlot?>()

    actual fun getRun(): RunContext? = runLocal.get()
    actual fun setRun(value: RunContext?) = runLocal.set(value)
    actual fun getRetry(): RetrySlot? = retryLocal.get()
    actual fun setRetry(value: RetrySlot?) = retryLocal.set(value)
}

internal actual fun blockingSleep(millis: Long) {
    if (millis > 0) Thread.sleep(millis)
}

internal actual fun currentTimeMillis(): Long = System.currentTimeMillis()

internal actual suspend fun platformContextElements(
    run: RunContext?,
    retry: RetrySlot?,
): CoroutineContext = JvmPlatformThreadContext(run, retry)

private class JvmPlatformThreadContext(
    private val run: RunContext?,
    private val retry: RetrySlot?,
) : ThreadContextElement<Pair<RunContext?, RetrySlot?>>,
    AbstractCoroutineContextElement(Key) {
    companion object Key : CoroutineContext.Key<JvmPlatformThreadContext>

    override fun updateThreadContext(context: CoroutineContext): Pair<RunContext?, RetrySlot?> {
        val old = PlatformContext.getRun() to PlatformContext.getRetry()
        if (run != null) PlatformContext.setRun(run)
        if (retry != null) PlatformContext.setRetry(retry)
        return old
    }

    override fun restoreThreadContext(
        context: CoroutineContext,
        oldState: Pair<RunContext?, RetrySlot?>,
    ) {
        PlatformContext.setRun(oldState.first)
        PlatformContext.setRetry(oldState.second)
    }
}
