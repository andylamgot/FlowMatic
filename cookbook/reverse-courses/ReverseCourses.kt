package io.flowmatic.cookbook.reversecourses

import io.flowmatic.BatchNode
import io.flowmatic.Flow
import io.flowmatic.Node
import io.flowmatic.SharedStore
import io.flowmatic.cookbook.LlmClient
import io.flowmatic.cookbook.defaultLlm
import io.flowmatic.cookbook.llmMode
import java.nio.file.Files
import java.nio.file.Path
import kotlin.io.path.isRegularFile
import kotlin.io.path.name
import kotlin.io.path.readText
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject

data class SourceFile(val path: String, val content: String)

fun loadSampleCode(dir: Path = resolveSampleCodeDir()): List<SourceFile> {
    if (!Files.isDirectory(dir)) return emptyList()
    return Files.list(dir).use { stream ->
        stream.filter { it.isRegularFile() }
            .sorted()
            .map { SourceFile(it.name.removeSuffix(".txt"), it.readText()) }
            .toList()
    }
}

fun resolveSampleCodeDir(): Path {
    val candidates = listOf(
        Path.of("sample-code"),
        Path.of("cookbook/reverse-courses/sample-code"),
    )
    return candidates.firstOrNull { Files.isDirectory(it) } ?: Path.of("sample-code")
}

class MapLessonsNode(private val llm: LlmClient) : BatchNode() {
    override fun prep(shared: SharedStore): Any? {
        @Suppress("UNCHECKED_CAST")
        return shared["files"] as List<SourceFile>
    }

    override fun exec(prepRes: Any?): Any? {
        val file = prepRes as SourceFile
        return llm.complete(
            system = "[task:course-map] Return JSON with path and lesson.",
            user = "Path: ${file.path}\nContent:\n${file.content}",
        )
    }

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["lessons"] = execRes
        return "default"
    }
}

class ReduceCourseNode(private val llm: LlmClient) : Node() {
    override fun prep(shared: SharedStore): Any? {
        @Suppress("UNCHECKED_CAST")
        val lessons = shared["lessons"] as List<*>
        return lessons.joinToString("\n")
    }

    override fun exec(prepRes: Any?): Any? = llm.complete(
        system = "[task:course-reduce] Return JSON with title, modules, and quiz.",
        user = "Lessons:\n${prepRes as String}",
    )

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        val json = execRes as String
        shared["course_json"] = json
        shared["course"] = Json.parseToJsonElement(json).jsonObject
        return null
    }
}

fun runReverseCourses(
    files: List<SourceFile> = loadSampleCode(),
    llm: LlmClient = defaultLlm(),
): Map<String, Any?> {
    val map = MapLessonsNode(llm)
    val reduce = ReduceCourseNode(llm)
    map then reduce
    val shared = mutableMapOf<String, Any?>("files" to files)
    Flow(map).run(shared)
    return shared
}

fun main() {
    val shared = runReverseCourses()
    println("mode=${llmMode()}")
    println(shared["course_json"])
}
