package io.flowmatic.cookbook.reverseprompt

import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.LlmClient
import io.flowmatic.cookbook.MockLlm
import io.flowmatic.cookbook.defaultLlm
import io.flowmatic.cookbook.llmMode

data class Reconstruction(val prompt: String, val skill: String)

fun parseReconstruction(raw: String): Reconstruction {
    val skillSplit = raw.split(Regex("(?im)^###\\s+RECONSTRUCTED\\s+SKILL\\s*$"))
    val promptPart = skillSplit[0]
    val skill = skillSplit.getOrElse(1) { "" }.trim()
    val promptSplit = promptPart.split(Regex("(?im)^###\\s+RECONSTRUCTED\\s+PROMPT\\s*$"))
    val prompt = promptSplit.getOrElse(1) { promptPart }.trim()
    return Reconstruction(prompt, skill)
}

class InferIntentNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? = shared["code"] as String

    override fun exec(prepRes: Any?): Any? = llm.complete(
        system = "[task:rp-intent] Infer the original developer intent from the code snippet.",
        user = prepRes as String,
    )

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["intent"] = execRes
        return "default"
    }
}

class ReconstructNode(
    private val llm: LlmClient,
    private val fallbackLlm: LlmClient,
) : Node(maxRetries = 2) {
    override fun prep(shared: SharedStore): Any? = shared

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:rp-reconstruct] Return ### RECONSTRUCTED PROMPT and ### RECONSTRUCTED SKILL.",
            user = "force_fail=${shared["force_fail"] == true}\nIntent: ${shared["intent"]}\nCode:\n${shared["code"]}",
        )
    }

    override fun execFallback(prepRes: Any?, exc: Throwable): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        shared["used_fallback"] = true
        shared["primary_error"] = exc.message
        return fallbackLlm.complete(
            system = "[task:rp-fallback] Reconstruct a prompt and skill after the primary model failed.",
            user = "Intent: ${shared["intent"]}\nCode:\n${shared["code"]}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val parsed = parseReconstruction(execRes as String)
        shared["prompt"] = parsed.prompt
        shared["skill"] = parsed.skill
        return "default"
    }
}

class ReviewNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? = shared

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:rp-review] Reply accept or revise.",
            user = "Prompt: ${shared["prompt"]}\nSkill: ${shared["skill"]}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val verdict = (execRes as String).trim().lowercase()
        shared["review"] = verdict
        val attempts = ((shared["review_attempts"] as? Int) ?: 0) + 1
        shared["review_attempts"] = attempts
        return if (verdict == "accept" || attempts >= 2) "accept" else "revise"
    }
}

fun runReversePrompt(
    code: String = SAMPLE_SNIPPET,
    forceFail: Boolean = false,
    llm: LlmClient = defaultLlm(),
    fallbackLlm: LlmClient = MockLlm(),
): Map<String, Any?> {
    val infer = InferIntentNode(llm)
    val reconstruct = ReconstructNode(llm, fallbackLlm)
    val review = ReviewNode(llm)
    infer then reconstruct
    reconstruct then review
    review - "revise" then reconstruct
    val shared = mutableMapOf<String, Any?>(
        "code" to code,
        "force_fail" to forceFail,
        "used_fallback" to false,
        "review_attempts" to 0,
    )
    Flow(infer).run(shared)
    return shared
}

const val SAMPLE_SNIPPET = """
class GuardedFlow {
    fun run() {
        if (steps > maxSteps) error("maxSteps")
        if (elapsed > timeout) error("timeout")
    }
}
"""

fun main() {
    println("mode=${llmMode()}")
    val shared = runReversePrompt()
    println("intent=${shared["intent"]}")
    println("review=${shared["review"]}")
    println("prompt=\n${shared["prompt"]}")
    println("skill=\n${shared["skill"]}")
}
