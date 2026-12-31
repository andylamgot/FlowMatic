package io.flowmatic.worker

import io.flowmatic.AsyncNode
import io.flowmatic.FlowConfigurationException
import io.flowmatic.FlowTimeoutException
import io.flowmatic.Flowmatic
import io.flowmatic.MaxStepsExceededException
import io.flowmatic.SharedStore
import io.flowmatic.workflow.NodeRegistry
import io.flowmatic.WorkflowCompileException
import io.flowmatic.workflow.WorkflowCompiler
import io.flowmatic.workflow.anyToJsonElement
import io.flowmatic.workflow.jsonObjectToShared
import io.flowmatic.workflow.sharedToJsonObject
import kotlin.js.Promise
import kotlinx.coroutines.DelicateCoroutinesApi
import kotlinx.coroutines.GlobalScope
import kotlinx.coroutines.await
import kotlinx.coroutines.promise
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.put

private val json = Json { ignoreUnknownKeys = true; prettyPrint = false }

@OptIn(DelicateCoroutinesApi::class, kotlin.js.ExperimentalJsExport::class)
@JsExport
fun handleFetch(request: dynamic, env: dynamic, ctx: dynamic): Promise<dynamic> =
    GlobalScope.promise { handleFetchSuspend(request, env) }

private suspend fun handleFetchSuspend(request: dynamic, env: dynamic): dynamic {
    val method = request.method as String
    val url = js("new URL(request.url)")
    val path = url.pathname as String

    log("info", "request", mapOf("method" to method, "path" to path))

    return try {
        when {
            method == "GET" && (path == "/" || path == "/health") -> jsonResponse(
                200,
                buildJsonObject {
                    put("ok", true)
                    put("name", Flowmatic.NAME)
                    put("version", Flowmatic.VERSION)
                },
            )
            method == "POST" && path == "/v1/run" -> runWorkflow(request, env)
            method == "OPTIONS" -> jsonResponse(204, buildJsonObject { })
            else -> jsonResponse(
                404,
                buildJsonObject {
                    put("ok", false)
                    put("error", "Not found")
                },
            )
        }
    } catch (exc: WorkflowCompileException) {
        jsonResponse(400, errorBody(exc.message ?: "Invalid workflow"))
    } catch (exc: FlowConfigurationException) {
        jsonResponse(400, errorBody(exc.message ?: "Invalid flow configuration"))
    } catch (exc: FlowTimeoutException) {
        jsonResponse(504, errorBody(exc.message ?: "Flow timed out"))
    } catch (exc: MaxStepsExceededException) {
        jsonResponse(429, errorBody(exc.message ?: "Flow exceeded max steps"))
    } catch (exc: Throwable) {
        log("error", "run_failed", mapOf("error" to (exc.message ?: exc.toString())))
        jsonResponse(500, errorBody("Workflow execution failed"))
    }
}

private suspend fun runWorkflow(request: dynamic, env: dynamic): dynamic {
    val raw = (request.text() as Promise<String>).await()
    if (raw.length > 256_000) {
        return jsonResponse(413, errorBody("Request body is too large"))
    }
    val payload = json.parseToJsonElement(raw).jsonObject
    val workflow = payload["workflow"]?.jsonObject
        ?: return jsonResponse(400, errorBody("Request must include a workflow object"))
    val input = payload["input"]?.jsonObject ?: JsonObject(emptyMap())

    val compiled = WorkflowCompiler(workerRegistry(env)).compile(workflow)
    val shared = jsonObjectToShared(input)
    val lastAction = compiled.flow.runAsync(shared, compiled.limits)

    log(
        "info",
        "run_complete",
        mapOf(
            "start" to compiled.startNodeId,
            "action" to (lastAction ?: "default"),
        ),
    )

    return jsonResponse(
        200,
        buildJsonObject {
            put("ok", true)
            put("action", lastAction)
            put("shared", sharedToJsonObject(shared))
        },
    )
}

private fun workerRegistry(env: dynamic): NodeRegistry = NodeRegistry()
    .register("CloudLLM") { spec ->
        CloudLlmNode(
            model = spec["model"]?.jsonPrimitive?.content ?: "gpt-4o",
            apiKey = env.OPENAI_API_KEY as? String,
            baseUrl = (env.OPENAI_BASE_URL as? String) ?: "https://api.openai.com/v1",
        )
    }
    .register("LocalLLM") { LocalLlmNode() }
    .register("Echo") { EchoNode() }

private class EchoNode : AsyncNode() {
    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["echo"] = shared["input"] ?: shared["prompt"]
        return "SUCCESS"
    }
}

private class CloudLlmNode(
    private val model: String,
    private val apiKey: String?,
    private val baseUrl: String,
) : AsyncNode(maxRetries = 2) {
    override suspend fun prepAsync(shared: SharedStore): Any? =
        (shared["prompt"] ?: shared["input"] ?: "").toString()

    override suspend fun execAsync(prepRes: Any?): Any? {
        if (apiKey.isNullOrBlank()) {
            return mapOf("ok" to false, "error" to "OPENAI_API_KEY is not configured")
        }
        val prompt = prepRes as String
        val body = buildJsonObject {
            put("model", model)
            put(
                "messages",
                anyToJsonElement(listOf(mapOf("role" to "user", "content" to prompt))),
            )
        }
        val response = fetchJson(
            url = "$baseUrl/chat/completions",
            apiKey = apiKey,
            body = json.encodeToString(JsonObject.serializer(), body),
        )
        val answer = extractChatContent(json.parseToJsonElement(response).jsonObject)
        return if (answer.isNullOrBlank()) {
            mapOf("ok" to false, "error" to "Cloud model returned an empty response")
        } else {
            mapOf("ok" to true, "answer" to answer)
        }
    }

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        @Suppress("UNCHECKED_CAST")
        val result = execRes as Map<String, Any?>
        return if (result["ok"] == true) {
            shared["provider"] = "cloud"
            shared["model"] = model
            shared["answer"] = result["answer"]
            "SUCCESS"
        } else {
            shared["cloud_error"] = result["error"]
            "FAIL"
        }
    }
}

private class LocalLlmNode : AsyncNode() {
    override suspend fun prepAsync(shared: SharedStore): Any? =
        (shared["prompt"] ?: shared["input"] ?: "").toString()

    override suspend fun execAsync(prepRes: Any?): Any? {
        val prompt = prepRes as String
        return "local-fallback: $prompt"
    }

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["provider"] = "local"
        shared["answer"] = execRes
        return "SUCCESS"
    }
}

private fun extractChatContent(parsed: JsonObject): String? {
    val choices = parsed["choices"]?.jsonArray ?: return null
    val message = choices.firstOrNull()?.jsonObject?.get("message")?.jsonObject ?: return null
    return message["content"]?.jsonPrimitive?.contentOrNull
}

private suspend fun fetchJson(url: String, apiKey: String, body: String): String {
    val headers: dynamic = js("({})")
    headers["content-type"] = "application/json"
    headers["authorization"] = "Bearer $apiKey"
    val init: dynamic = js("({})")
    init.method = "POST"
    init.headers = headers
    init.body = body
    val response = (js("fetch")(url, init) as Promise<dynamic>).await()
    val text = (response.text() as Promise<String>).await()
    val status = response.status as Int
    if (status !in 200..299) {
        throw IllegalStateException("Cloud model HTTP $status")
    }
    return text
}

private fun jsonResponse(status: Int, body: JsonObject): dynamic {
    val headers: dynamic = js("({})")
    headers["content-type"] = "application/json; charset=utf-8"
    headers["cache-control"] = "no-store"
    val init: dynamic = js("({})")
    init.status = status
    init.headers = headers
    val encoded = if (status == 204) "" else json.encodeToString(JsonObject.serializer(), body)
    return js("new Response(encoded, init)")
}

private fun errorBody(message: String): JsonObject = buildJsonObject {
    put("ok", false)
    put("error", message)
}

private fun log(level: String, event: String, fields: Map<String, String>) {
    val payload = buildJsonObject {
        put("level", level)
        put("event", event)
        fields.forEach { (k, v) -> put(k, v) }
    }
    val line = json.encodeToString(JsonObject.serializer(), payload)
    if (level == "error") {
        console.error(line)
    } else {
        console.log(line)
    }
}
