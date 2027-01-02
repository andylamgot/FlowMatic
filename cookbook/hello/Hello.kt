package io.flowmatic.cookbook.hello

import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.llmMode

class HelloNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["message"] = "hello from Flowmatic"
        return shared["message"]
    }
}

fun runHello(): Map<String, Any?> {
    val shared = mutableMapOf<String, Any?>()
    Flow(HelloNode()).run(shared)
    return shared
}

fun main() {
    println("mode=${llmMode()}")
    println(runHello()["message"])
}
