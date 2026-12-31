package io.flowmatic

import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope

open class AsyncBatchNode(
    maxRetries: Int = 1,
    wait: kotlin.time.Duration = kotlin.time.Duration.ZERO,
) : AsyncNode(maxRetries, wait) {
    override suspend fun execInternalAsync(prepRes: Any?): Any? {
        val items = asItemList(prepRes)
        val results = mutableListOf<Any?>()
        for (item in items) {
            results += withFreshRetryAsync { super.execInternalAsync(item) }
        }
        return results
    }
}

open class AsyncParallelBatchNode(
    maxRetries: Int = 1,
    wait: kotlin.time.Duration = kotlin.time.Duration.ZERO,
) : AsyncNode(maxRetries, wait) {
    override suspend fun execInternalAsync(prepRes: Any?): Any? = coroutineScope {
        val items = asItemList(prepRes)
        items.map { item ->
            async {
                withFreshRetryAsync { this@AsyncParallelBatchNode.execInternalAsyncItem(item) }
            }
        }.awaitAll()
    }

    private suspend fun execInternalAsyncItem(item: Any?): Any? = super.execInternalAsync(item)
}
