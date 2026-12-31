package io.flowmatic.runtime

import kotlin.coroutines.Continuation
import kotlin.coroutines.ContinuationInterceptor
import kotlin.coroutines.CoroutineContext

internal actual object PlatformContext {
    private var run: RunContext? = null
    private var retry: RetrySlot? = null

    actual fun getRun(): RunContext? = run
    actual fun setRun(value: RunContext?) {
        run = value
    }
    actual fun getRetry(): RetrySlot? = retry
    actual fun setRetry(value: RetrySlot?) {
        retry = value
    }
}

internal actual fun blockingSleep(millis: Long) {
    if (millis <= 0) return
    val start = currentTimeMillis()
    while (currentTimeMillis() - start < millis) {
        // Workers should use the async APIs; this only exists for sync Node.wait.
    }
}

internal actual fun currentTimeMillis(): Long = kotlin.js.Date.now().toLong()

internal actual suspend fun platformContextElements(
    run: RunContext?,
    retry: RetrySlot?,
): CoroutineContext {
    val delegate = kotlin.coroutines.coroutineContext[ContinuationInterceptor]
        ?: error("JS coroutine is missing a ContinuationInterceptor")
    return JsPlatformContextInterceptor(delegate)
}

/**
 * JS is single-threaded but concurrent requests interleave at await points.
 * On every resume, copy [RunContext] and [RetrySlot] from the coroutine
 * context into the holder that non-suspend node methods read.
 */
private class JsPlatformContextInterceptor(
    private val delegate: ContinuationInterceptor,
) : ContinuationInterceptor {
    override val key: CoroutineContext.Key<*> = ContinuationInterceptor

    override fun <T> interceptContinuation(continuation: Continuation<T>): Continuation<T> {
        val restoring = object : Continuation<T> {
            override val context: CoroutineContext = continuation.context

            override fun resumeWith(result: Result<T>) {
                val previousRun = PlatformContext.getRun()
                val previousRetry = PlatformContext.getRetry()
                continuation.context[RunContext]?.let { PlatformContext.setRun(it) }
                continuation.context[RetrySlot]?.let { PlatformContext.setRetry(it) }
                try {
                    continuation.resumeWith(result)
                } finally {
                    PlatformContext.setRun(previousRun)
                    PlatformContext.setRetry(previousRetry)
                }
            }
        }
        return delegate.interceptContinuation(restoring)
    }

    override fun releaseInterceptedContinuation(continuation: Continuation<*>) {
        delegate.releaseInterceptedContinuation(continuation)
    }
}
