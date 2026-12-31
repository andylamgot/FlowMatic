package io.flowmatic

import io.flowmatic.workflow.NodeRegistry
import io.flowmatic.workflow.WorkflowCompiler
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.test.runTest
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonPrimitive

class FlowmaticCoreTest {
    @Test
    fun sequenceAndBranching() {
        val shared = mutableMapOf<String, Any?>()
        val start = NumberNode(5)
        val check = CheckPositiveNode()
        val addPositive = AddNode(10)
        val addNegative = AddNode(-20)
        start then check
        check - "positive" then addPositive
        check - "negative" then addNegative

        val last = Flow(start).run(shared)
        assertEquals(15, shared["current"])
        assertNull(last)
    }

    @Test
    fun nestedFlowPropagatesAction() {
        val shared = mutableMapOf<String, Any?>()
        val innerStart = NumberNode(100)
        val innerEnd = SignalNode("inner_done")
        innerStart then innerEnd
        val inner = Flow(innerStart)
        val pathB = PathNode("B")
        inner - "inner_done" then pathB
        val last = Flow(inner).run(shared)
        assertEquals("B", shared["path"])
        assertNull(last)
    }

    @Test
    fun retriesThenFallback() {
        val node = FallbackNode(shouldFail = true, maxRetries = 3)
        val shared = mutableMapOf<String, Any?>()
        node.run(shared)
        assertEquals(3, node.attempts)
        assertEquals("fallback", shared["result"])
    }

    @Test
    fun maxRetriesBelowOneRejected() {
        assertFailsWith<FlowConfigurationException> { Node(maxRetries = 0) }
        assertFailsWith<FlowConfigurationException> { AsyncNode(maxRetries = -1) }
    }

    @Test
    fun missingStartNodeRejected() {
        assertFailsWith<FlowConfigurationException> { Flow().run(mutableMapOf()) }
        runTest {
            assertFailsWith<FlowConfigurationException> { AsyncFlow().runAsync(mutableMapOf()) }
        }
    }

    @Test
    fun batchNodeTreatsNullPrepAsEmpty() {
        val node = object : BatchNode() {
            override fun exec(prepRes: Any?): Any? = prepRes
            override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
                shared["results"] = execRes
                return null
            }
        }
        val shared = mutableMapOf<String, Any?>()
        node.run(shared)
        assertEquals(emptyList<Any?>(), shared["results"])
    }

    @Test
    fun asyncBatchTreatsNullPrepAsEmpty() = runTest {
        val node = object : AsyncBatchNode() {
            override suspend fun execAsync(prepRes: Any?): Any? = prepRes
            override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
                shared["results"] = execRes
                return null
            }
        }
        val shared = mutableMapOf<String, Any?>()
        node.runAsync(shared)
        assertEquals(emptyList<Any?>(), shared["results"])
    }

    @Test
    fun parallelBatchTreatsNullPrepAsEmpty() = runTest {
        val node = object : AsyncParallelBatchNode() {
            override suspend fun execAsync(prepRes: Any?): Any? = prepRes
            override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
                shared["results"] = execRes
                return null
            }
        }
        val shared = mutableMapOf<String, Any?>()
        node.runAsync(shared)
        assertEquals(emptyList<Any?>(), shared["results"])
    }

    @Test
    fun setParamsCopiesInput() {
        val node = Node()
        val params = mutableMapOf<String, Any?>("k" to "v")
        node.setParams(params)
        params["k"] = "mutated"
        assertEquals("v", node.params["k"])
    }

    @Test
    fun paramsDoNotLeakAcrossNodesOrRuns() {
        val mutator = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                params["seen"] = "mutator"
                return null
            }
        }
        val reader = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                shared["later"] = params.toMap()
                return null
            }
        }
        mutator then reader
        val flow = Flow(mutator)
        flow.setParams(mapOf("id" to 1))
        val shared = mutableMapOf<String, Any?>()
        flow.run(shared)
        assertEquals(mapOf<String, Any?>("id" to 1), shared["later"])
        assertEquals(mapOf<String, Any?>("id" to 1), flow.params.toMap())

        val capture = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                @Suppress("UNCHECKED_CAST")
                val runs = shared.getOrPut("runs") { mutableListOf<Map<String, Any?>>() } as MutableList<Map<String, Any?>>
                runs += params.toMap()
                return null
            }
        }
        val reuse = Flow(capture)
        val reuseShared = mutableMapOf<String, Any?>()
        reuse.setParams(mapOf("run" to 1))
        reuse.run(reuseShared)
        reuse.setParams(mapOf("run" to 2))
        reuse.run(reuseShared)
        assertEquals(listOf(mapOf("run" to 1), mapOf("run" to 2)), reuseShared["runs"])
        assertTrue(capture.params.isEmpty())
    }

    @Test
    fun parallelRetriesAreIsolatedPerItem() = runTest {
        val node = ParallelAlwaysFail()
        assertFailsWith<IllegalStateException> { node.runAsync(mutableMapOf()) }
        assertEquals(listOf(0, 1, 2), node.attempts)
        assertEquals(listOf(0, 1, 2), node.seen)
    }

    @Test
    fun parallelFlakyItemsRetryIndependently() = runTest {
        val node = ParallelFlaky(
            mapOf(
                "A" to listOf(50L to false, 0L to true),
                "B" to listOf(10L to false, 10L to false, 20L to true),
            ),
        )
        val shared = mutableMapOf<String, Any?>()
        node.runAsync(shared)
        assertEquals(listOf("A", "B"), shared["results"])
        assertEquals(listOf(0, 1), node.calls.getValue("A"))
        assertEquals(listOf(0, 1, 2), node.calls.getValue("B"))
    }

    @Test
    fun concurrentTenantsDoNotLeakSharedState() = runTest {
        val writer = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                shared["tenant"] = params["tenant"]
                shared["marker"] = params["tenant"]
                return null
            }
        }
        val flow = Flow(writer)
        coroutineScope {
            val jobs = (1..20).map { index ->
                async {
                    val shared = mutableMapOf<String, Any?>()
                    flow.setParams(mapOf("tenant" to "t$index"))
                    // Each run must use its own shared store; params are copied per run.
                    val local = Flow(object : Node() {
                        override fun prep(shared: SharedStore): Any? {
                            shared["tenant"] = "t$index"
                            return null
                        }
                    })
                    local.run(shared)
                    shared
                }
            }
            val results = jobs.awaitAll()
            results.forEachIndexed { index, shared ->
                assertEquals("t${index + 1}", shared["tenant"])
            }
        }

        val compiled = compiler().compile(
            """
            {"start_node_id":"echo","nodes":[{"id":"echo","type":"Echo"}],"edges":[{"source":"echo","action":"SUCCESS","target":null}]}
            """.trimIndent(),
        )
        coroutineScope {
            val jobs = (1..16).map { index ->
                async {
                    val shared = mutableMapOf<String, Any?>("tenant" to "tenant-$index", "value" to index)
                    compiled.flow.runAsync(shared)
                    shared
                }
            }
            jobs.awaitAll().forEachIndexed { index, shared ->
                assertEquals("tenant-${index + 1}", shared["tenant"])
                assertEquals(index + 1, shared["echo"])
            }
        }
    }

    @Test
    fun jsonCompilerBuildsRunnableFlowAndNullTargetEndsRun() = runTest {
        val compiled = compiler().compile(
            """
            {"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
            """.trimIndent(),
        )
        val shared = mutableMapOf<String, Any?>("prompt" to "hello", "force_fail" to true)
        val last = compiled.flow.runAsync(shared)
        assertEquals("SUCCESS", last)
        assertEquals("local", shared["provider"])
        assertEquals("gpt-4o", (compiled.nodes.getValue("primary_cloud_ai") as CloudLlmNode).model)
    }

    @Test
    fun jsonCompilerRejectsMissingStartDanglingEdgeAndUnknownType() {
        val compiler = compiler()
        val missingStart = assertFailsWith<WorkflowCompileException> {
            compiler.compile("""{"nodes":[{"id":"a","type":"Echo"}],"edges":[]}""")
        }
        assertTrue(missingStart.message!!.contains("start_node_id"))

        val unknownStart = assertFailsWith<WorkflowCompileException> {
            compiler.compile("""{"start_node_id":"missing","nodes":[{"id":"a","type":"Echo"}],"edges":[]}""")
        }
        assertTrue(unknownStart.message!!.contains("does not match any node"))

        val dangling = assertFailsWith<WorkflowCompileException> {
            compiler.compile(
                """{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":[{"source":"a","action":"SUCCESS","target":"ghost"}]}""",
            )
        }
        assertTrue(dangling.message!!.contains("Dangling edge"))

        val unknownType = assertFailsWith<WorkflowCompileException> {
            compiler.compile("""{"start_node_id":"a","nodes":[{"id":"a","type":"Nope"}],"edges":[]}""")
        }
        assertTrue(unknownType.message!!.contains("Unknown node type"))
    }

    @Test
    fun maxStepsStopsCyclicFlow() {
        val loop = object : Node() {
            override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? = "again"
        }
        loop - "again" then loop
        val flow = Flow(loop, limits = RunLimits(timeout = 5.seconds, maxSteps = 8))
        val error = assertFailsWith<MaxStepsExceededException> { flow.run(mutableMapOf()) }
        assertTrue(error.message!!.contains("maxSteps=8"))
    }

    @Test
    fun timeoutStopsSlowAsyncFlow() = runTest {
        val slow = object : AsyncNode() {
            override suspend fun execAsync(prepRes: Any?): Any? {
                delay(200)
                return "ok"
            }

            override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? = "again"
        }
        slow - "again" then slow
        val flow = AsyncFlow(slow, limits = RunLimits(timeout = 50.milliseconds, maxSteps = 100))
        assertFailsWith<FlowTimeoutException> { flow.runAsync(mutableMapOf()) }
    }

    @Test
    fun batchFlowAndAsyncBatchFlowProcessItems() = runTest {
        val process = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                val key = params["key"] as String
                @Suppress("UNCHECKED_CAST")
                val input = shared["input"] as Map<String, Int>
                @Suppress("UNCHECKED_CAST")
                val results = shared.getOrPut("results") { mutableMapOf<String, Int>() } as MutableMap<String, Int>
                results[key] = input.getValue(key) * 2
                return null
            }
        }
        val batch = object : BatchFlow(process) {
            override fun prep(shared: SharedStore): Any? {
                @Suppress("UNCHECKED_CAST")
                val input = shared["input"] as Map<String, Int>
                return input.keys.map { mapOf("key" to it) }
            }
        }
        val shared = mutableMapOf<String, Any?>("input" to mapOf("a" to 1, "b" to 2))
        batch.run(shared)
        assertEquals(mapOf("a" to 2, "b" to 4), shared["results"])

        val asyncProcess = object : AsyncNode() {
            override suspend fun prepAsync(shared: SharedStore): Any? {
                val key = params["key"] as String
                @Suppress("UNCHECKED_CAST")
                val input = shared["input"] as Map<String, Int>
                @Suppress("UNCHECKED_CAST")
                val results = shared.getOrPut("asyncResults") { mutableMapOf<String, Int>() } as MutableMap<String, Int>
                results[key] = input.getValue(key) * 3
                return null
            }
        }
        val asyncBatch = object : AsyncBatchFlow(asyncProcess) {
            override suspend fun prepAsync(shared: SharedStore): Any? {
                @Suppress("UNCHECKED_CAST")
                val input = shared["input"] as Map<String, Int>
                return input.keys.map { mapOf("key" to it) }
            }
        }
        asyncBatch.runAsync(shared)
        assertEquals(mapOf("a" to 3, "b" to 6), shared["asyncResults"])
    }

    @Test
    fun unknownActionDoesNotFollowDefaultEdge() {
        val start = object : Node() {
            override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? = "nope"
        }
        val after = object : Node() {
            override fun prep(shared: SharedStore): Any? {
                shared["after"] = true
                return null
            }
        }
        start then after
        val shared = mutableMapOf<String, Any?>()
        val last = Flow(start).run(shared)
        assertEquals("nope", last)
        assertFalse(shared.containsKey("after"))
    }

    private fun compiler(): WorkflowCompiler {
        val registry = NodeRegistry()
            .register("Echo") { EchoNode() }
            .register("CloudLLM") { spec -> CloudLlmNode(spec.string("model") ?: "gpt-4o") }
            .register("LocalLLM") { LocalLlmNode() }
        return WorkflowCompiler(registry)
    }
}

private fun JsonObject.string(key: String): String? = this[key]?.jsonPrimitive?.content

private class NumberNode(private val number: Int) : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["current"] = number
        return null
    }
}

private class AddNode(private val number: Int) : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["current"] = (shared["current"] as Int) + number
        return null
    }
}

private class CheckPositiveNode : Node() {
    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? =
        if ((shared["current"] as Int) >= 0) "positive" else "negative"
}

private class SignalNode(private val signal: String) : Node() {
    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? = signal
}

private class PathNode(private val path: String) : Node() {
    override fun prep(shared: SharedStore): Any? {
        shared["path"] = path
        return null
    }
}

private class FallbackNode(
    private val shouldFail: Boolean,
    maxRetries: Int,
) : Node(maxRetries = maxRetries) {
    var attempts = 0
    override fun exec(prepRes: Any?): Any? {
        attempts += 1
        if (shouldFail) error("Intentional failure")
        return "success"
    }

    override fun execFallback(prepRes: Any?, exc: Throwable): Any? = "fallback"

    override fun post(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["result"] = execRes
        return null
    }
}

private class ParallelAlwaysFail : AsyncParallelBatchNode(maxRetries = 3) {
    val attempts = mutableListOf<Int>()
    val seen = mutableListOf<Int>()

    override suspend fun prepAsync(shared: SharedStore): Any? = listOf("bad", "late")

    override suspend fun execAsync(prepRes: Any?): Any? {
        if (prepRes == "late") {
            delay(50)
            return "ok"
        }
        val number = curRetry
        attempts += number
        if (number == 2) delay(10)
        seen += curRetry
        error("bad")
    }
}

private class ParallelFlaky(
    private val plan: Map<String, List<Pair<Long, Boolean>>>,
) : AsyncParallelBatchNode(maxRetries = 3) {
    val calls = plan.keys.associateWith { mutableListOf<Int>() }.toMutableMap()

    override suspend fun prepAsync(shared: SharedStore): Any? = plan.keys.toList()

    override suspend fun execAsync(prepRes: Any?): Any? {
        val item = prepRes as String
        val step = plan.getValue(item)[calls.getValue(item).size]
        delay(step.first)
        calls.getValue(item) += curRetry
        if (!step.second) error(item)
        return item
    }

    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["results"] = execRes
        return null
    }
}

private class EchoNode : AsyncNode() {
    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["echo"] = shared["value"]
        return "SUCCESS"
    }
}

private class CloudLlmNode(val model: String) : AsyncNode() {
    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        return if (shared["force_fail"] == true) {
            "FAIL"
        } else {
            shared["provider"] = "cloud"
            shared["answer"] = "cloud:$model:${shared["prompt"]}"
            "SUCCESS"
        }
    }
}

private class LocalLlmNode : AsyncNode() {
    override suspend fun postAsync(shared: SharedStore, prepRes: Any?, execRes: Any?): String? {
        shared["provider"] = "local"
        shared["answer"] = "local:${shared["prompt"]}"
        return "SUCCESS"
    }
}
