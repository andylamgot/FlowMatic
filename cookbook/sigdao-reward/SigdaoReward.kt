package io.flowmatic.cookbook.reward

import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.LlmClient
import io.flowmatic.cookbook.defaultLlm
import io.flowmatic.cookbook.llmMode
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

fun interface Approver {
    fun decide(summary: String): String
}

class ScriptedApprover(private val decision: String = "approve") : Approver {
    override fun decide(summary: String): String = decision
}

class ConsoleApprover : Approver {
    override fun decide(summary: String): String {
        println(summary)
        print("Approve payout? [y/N] ")
        val line = readlnOrNull()?.trim()?.lowercase().orEmpty()
        return if (line == "y" || line == "yes") "approve" else "reject"
    }
}

fun defaultApprover(): Approver =
    if (System.getenv("FLOWMATIC_HITL") == "cli") ConsoleApprover() else ScriptedApprover("approve")

class VerifyTaskNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? = shared

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:reward-verify] Return JSON {verified, reason} for the submitted task.",
            user = "Task: ${shared["task"]}\nEvidence: ${shared["evidence"]}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val parsed = Json.parseToJsonElement(execRes as String).jsonObject
        val verified = parsed.getValue("verified").jsonPrimitive.boolean
        shared["verified"] = verified
        shared["verify_reason"] = parsed.getValue("reason").jsonPrimitive.content
        return if (verified) "verified" else "rejected"
    }
}

class ApproveNode(private val approver: Approver) : Node() {
    override fun prep(shared: SharedStore): Any? =
        "Task ${shared["task"]} verified=${shared["verified"]} reason=${shared["verify_reason"]}"

    override fun exec(prepRes: Any?): Any? = approver.decide(prepRes as String)

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val decision = execRes as String
        shared["decision"] = decision
        return decision
    }
}

class MockPayoutNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["payout"] = mapOf(
            "status" to "mocked",
            "asset" to "SIGDAO",
            "network" to "signum-mock",
            "note" to "No chain transaction was sent. Optional on-chain runtimes live in smartc/ on main.",
        )
        shared["status"] = "paid-mock"
        return null
    }
}

class HoldNode : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["status"] = "held"
        shared["payout"] = null
        return null
    }
}

fun runSigdaoReward(
    task: String = "Bettermi fitness goal",
    evidence: String = "Completed daily steps goal and logged the session.",
    llm: LlmClient = defaultLlm(),
    approver: Approver = defaultApprover(),
): Map<String, Any?> {
    val verify = VerifyTaskNode(llm)
    val approve = ApproveNode(approver)
    val payout = MockPayoutNode()
    val hold = HoldNode()
    verify - "verified" then approve
    verify - "rejected" then hold
    approve - "approve" then payout
    approve - "reject" then hold
    val shared = mutableMapOf<String, Any?>("task" to task, "evidence" to evidence)
    Flow(verify).run(shared)
    return shared
}

fun main() {
    val shared = runSigdaoReward()
    println("mode=${llmMode()}")
    println("verified=${shared["verified"]}")
    println("decision=${shared["decision"]}")
    println("status=${shared["status"]}")
    println("payout=${shared["payout"]}")
}
