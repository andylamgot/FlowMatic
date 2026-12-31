package io.flowmatic.examples

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlinx.coroutines.test.runTest

class ExamplesTest {
    @Test
    fun helloExample() {
        assertEquals("hello from Flowmatic", runHello()["message"])
    }

    @Test
    fun branchingRetriesUntilPass() {
        val shared = runBranching(40)
        assertEquals("pass", shared["result"])
        assertEquals(2, shared["attempts"])
        assertEquals(70, shared["score"])
    }

    @Test
    fun mapReduceSumsValues() {
        assertEquals((0..99).sum(), runMapReduce((0..99).toList()))
    }

    @Test
    fun jsonWorkflowFallsBackToLocalModel() = runTest {
        val shared = runJsonWorkflow(forceFail = true)
        assertEquals("local:ping", shared["answer"])
    }

    @Test
    fun jsonWorkflowUsesCloudModelOnSuccess() = runTest {
        val shared = runJsonWorkflow(forceFail = false)
        assertEquals("cloud:gpt-4o:ping", shared["answer"])
    }
}
