package io.flowmatic.examples

import io.flowmatic.BatchNode
import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore

class ChunkSumNode(private val chunkSize: Int = 10) : BatchNode() {
    override fun prep(shared: SharedStore): Any? {
        @Suppress("UNCHECKED_CAST")
        val values = shared["values"] as List<Int>
        return values.chunked(chunkSize)
    }

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        return (prepRes as List<Int>).sum()
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["chunkSums"] = execRes
        return "default"
    }
}

class ReduceSumNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        @Suppress("UNCHECKED_CAST")
        val chunks = shared["chunkSums"] as List<Int>
        shared["total"] = chunks.sum()
        return null
    }
}

fun runMapReduce(values: List<Int>): Int {
    val chunk = ChunkSumNode()
    val reduce = ReduceSumNode()
    chunk then reduce
    val shared = mutableMapOf<String, Any?>("values" to values)
    Flow(chunk).run(shared)
    return shared["total"] as Int
}
