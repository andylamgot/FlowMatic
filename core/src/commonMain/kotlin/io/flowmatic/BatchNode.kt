package io.flowmatic

/**
 * Runs [exec] once per item from [prep]. A null prep result is treated as empty.
 */
open class BatchNode(
    maxRetries: Int = 1,
    wait: kotlin.time.Duration = kotlin.time.Duration.ZERO,
) : Node(maxRetries, wait) {
    override fun execInternal(prepRes: Any?): Any? {
        val items = asItemList(prepRes)
        return items.map { item ->
            io.flowmatic.runtime.Runtime.withFreshRetry {
                super.execInternal(item)
            }
        }
    }
}

internal fun asItemList(prepRes: Any?): List<Any?> = when (prepRes) {
    null -> emptyList()
    is Iterable<*> -> prepRes.toList()
    is Array<*> -> prepRes.toList()
    else -> listOf(prepRes)
}
