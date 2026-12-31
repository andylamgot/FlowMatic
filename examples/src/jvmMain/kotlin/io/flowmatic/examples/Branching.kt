package io.flowmatic.examples

import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore

class ScoreNode : Node() {
    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val score = shared["score"] as Int
        return if (score >= 70) "pass" else "retry"
    }
}

class PassNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["result"] = "pass"
        return null
    }
}

class RetryNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["score"] = (shared["score"] as Int) + 15
        shared["attempts"] = ((shared["attempts"] as? Int) ?: 0) + 1
        return null
    }
}

fun runBranching(initialScore: Int): Map<String, Any?> {
    val score = ScoreNode()
    val pass = PassNode()
    val retry = RetryNode()
    score - "pass" then pass
    score - "retry" then retry
    retry then score
    val shared = mutableMapOf<String, Any?>("score" to initialScore, "attempts" to 0)
    Flow(score).run(shared)
    return shared
}
