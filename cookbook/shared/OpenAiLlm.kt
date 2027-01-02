package io.flowmatic.cookbook

import java.net.URI
import java.net.http.HttpClient
import java.net.http.HttpRequest
import java.net.http.HttpResponse
import java.time.Duration
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray
import kotlinx.serialization.json.putJsonObject

class OpenAiCompatibleLlm(
    private val apiKey: String,
    private val baseUrl: String,
    private val model: String,
) : LlmClient {
    private val http = HttpClient.newBuilder().connectTimeout(Duration.ofSeconds(20)).build()
    private val json = Json { ignoreUnknownKeys = true }

    override fun complete(system: String, user: String): String {
        val body = buildJsonObject {
            put("model", model)
            putJsonArray("messages") {
                add(
                    buildJsonObject {
                        put("role", "system")
                        put("content", system)
                    },
                )
                add(
                    buildJsonObject {
                        put("role", "user")
                        put("content", user)
                    },
                )
            }
        }
        val request = HttpRequest.newBuilder()
            .uri(URI.create(baseUrl.trimEnd('/') + "/chat/completions"))
            .timeout(Duration.ofSeconds(60))
            .header("content-type", "application/json")
            .header("authorization", "Bearer $apiKey")
            .POST(HttpRequest.BodyPublishers.ofString(json.encodeToString(kotlinx.serialization.json.JsonObject.serializer(), body)))
            .build()
        val response = http.send(request, HttpResponse.BodyHandlers.ofString())
        if (response.statusCode() !in 200..299) {
            error("LLM HTTP ${response.statusCode()}: ${response.body().take(300)}")
        }
        val parsed = json.parseToJsonElement(response.body()).jsonObject
        val content = parsed["choices"]?.jsonArray
            ?.firstOrNull()
            ?.jsonObject
            ?.get("message")
            ?.jsonObject
            ?.get("content")
            ?.jsonPrimitive
            ?.contentOrNull
        return content?.trim().orEmpty().ifBlank { error("LLM returned an empty response") }
    }

    companion object {
        fun fromEnv(apiKey: String): OpenAiCompatibleLlm = OpenAiCompatibleLlm(
            apiKey = apiKey,
            baseUrl = System.getenv("OPENAI_BASE_URL") ?: "https://api.openai.com/v1",
            model = System.getenv("OPENAI_MODEL") ?: "gpt-4o-mini",
        )
    }
}
