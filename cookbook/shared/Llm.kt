package io.flowmatic.cookbook

interface LlmClient {
    fun complete(system: String, user: String): String
}

fun defaultLlm(): LlmClient {
    val key = System.getenv("OPENAI_API_KEY")
    return if (key.isNullOrBlank()) MockLlm() else OpenAiCompatibleLlm.fromEnv(key)
}

fun llmMode(): String =
    if (System.getenv("OPENAI_API_KEY").isNullOrBlank()) "mock" else "openai-compatible"
