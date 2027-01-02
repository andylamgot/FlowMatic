package io.flowmatic.cookbook.reversemind

import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.LlmClient
import io.flowmatic.cookbook.defaultLlm
import io.flowmatic.cookbook.llmMode
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive

data class PublicProfile(val handle: String, val bio: String)
data class PublicPost(val handle: String, val text: String)

interface PublicSignalTools {
    fun fetchProfile(handle: String): PublicProfile
    fun fetchPosts(handle: String): List<PublicPost>
}

class MockPublicSignalTools : PublicSignalTools {
    override fun fetchProfile(handle: String): PublicProfile = PublicProfile(
        handle = handle.removePrefix("@"),
        bio = "Mock public GitHub bio for ${handle.removePrefix("@")}.",
    )

    override fun fetchPosts(handle: String): List<PublicPost> {
        val clean = handle.removePrefix("@")
        return listOf(
            PublicPost(clean, "Mock public event: opened a repository."),
            PublicPost(clean, "Mock public event: pushed to the default branch."),
        )
    }
}

class DecideNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? = shared

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:rm-decide] Choose fetch_profile, fetch_posts, or summarize.",
            user = "Handle: ${shared["handle"]}\nObservation: ${shared["observation"] ?: "none"}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val parsed = Json.parseToJsonElement(execRes as String).jsonObject
        val action = parsed.getValue("action").jsonPrimitive.content
        shared["decision"] = action
        return action
    }
}

class FetchProfileNode(private val tools: PublicSignalTools) : Node() {
    override fun prep(shared: SharedStore): Any? = tools.fetchProfile(shared["handle"] as String)

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val profile = prepRes as PublicProfile
        shared["profile"] = profile
        shared["observation"] = "profile:${profile.bio}"
        return "decide"
    }
}

class FetchPostsNode(private val tools: PublicSignalTools) : Node() {
    override fun prep(shared: SharedStore): Any? = tools.fetchPosts(shared["handle"] as String)

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        @Suppress("UNCHECKED_CAST")
        val posts = prepRes as List<PublicPost>
        shared["posts"] = posts
        val previous = shared["observation"] ?: ""
        shared["observation"] = "$previous posts:${posts.joinToString(" | ") { it.text }}"
        return "decide"
    }
}

class SummarizeNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? = shared

    override fun exec(prepRes: Any?): Any? {
        @Suppress("UNCHECKED_CAST")
        val shared = prepRes as SharedStore
        return llm.complete(
            system = "[task:rm-persona] Write a labelled persona summary from public signals only.",
            user = "Handle: ${shared["handle"]}\nObservation: ${shared["observation"]}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["persona"] = execRes
        return "done"
    }
}

fun runReverseMind(
    handle: String = "@andylamgot",
    llm: LlmClient = defaultLlm(),
    tools: PublicSignalTools = MockPublicSignalTools(),
): Map<String, Any?> {
    val decide = DecideNode(llm)
    val profile = FetchProfileNode(tools)
    val posts = FetchPostsNode(tools)
    val summarize = SummarizeNode(llm)
    decide - "fetch_profile" then profile
    decide - "fetch_posts" then posts
    decide - "summarize" then summarize
    profile - "decide" then decide
    posts - "decide" then decide
    val shared = mutableMapOf<String, Any?>("handle" to handle, "observation" to "none")
    Flow(decide).run(shared)
    return shared
}

fun main() {
    val shared = runReverseMind()
    println("mode=${llmMode()}")
    println(shared["persona"])
}
