package io.flowmatic

/**
 * Replays the inner graph once per param map returned by [prep].
 * A null prep result is treated as an empty batch.
 */
open class BatchFlow(
    start: BaseNode? = null,
    limits: RunLimits = RunLimits.Default,
) : Flow(start, limits) {
    override fun runInternal(shared: SharedStore): String? {
        val prepRes = prep(shared)
        val batches = asParamBatches(prepRes)
        for (batchParams in batches) {
            val merged = params.toMutableMap()
            merged.putAll(batchParams)
            orchestrate(shared, merged)
        }
        return post(shared, prepRes, null)
    }
}

@Suppress("UNCHECKED_CAST")
internal fun asParamBatches(prepRes: Any?): List<Map<String, Any?>> {
    if (prepRes == null) return emptyList()
    val items = asItemList(prepRes)
    return items.map { item ->
        when (item) {
            null -> emptyMap()
            is Map<*, *> -> item.entries.associate { (k, v) -> k.toString() to v }
            else -> throw FlowConfigurationException(
                "BatchFlow prep must return a list of param maps, got ${item::class.simpleName}",
            )
        }
    }
}
