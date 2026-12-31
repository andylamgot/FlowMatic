package io.flowmatic

/** In-memory store shared by every node in a single run. */
typealias SharedStore = MutableMap<String, Any?>

/** Batch identifiers passed from a parent flow into child nodes. */
typealias Params = MutableMap<String, Any?>

internal fun copyParams(params: Map<String, Any?>?): Params =
    params?.toMutableMap() ?: mutableMapOf()
