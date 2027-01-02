package io.flowmatic.cookbook

import io.flowmatic.cookbook.foreword.runForeword
import io.flowmatic.cookbook.hello.runHello
import io.flowmatic.cookbook.reversecourses.runReverseCourses
import io.flowmatic.cookbook.reversemind.runReverseMind
import io.flowmatic.cookbook.reverseprompt.runReversePrompt
import io.flowmatic.cookbook.reward.ScriptedApprover
import io.flowmatic.cookbook.reward.runSigdaoReward
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue
import kotlinx.coroutines.test.runTest
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject

class CookbookTest {
    @Test
    fun helloExample() {
        assertEquals("hello from Flowmatic", runHello()["message"])
    }

    @Test
    fun reversePromptReconstructsPromptAndSkill() {
        val shared = runReversePrompt(llm = MockLlm())
        assertEquals("accept", shared["review"])
        assertTrue((shared["prompt"] as String).contains("guardrail", ignoreCase = true) || (shared["intent"] as String).isNotBlank())
        assertTrue((shared["skill"] as String).contains("Skill Name"))
        assertEquals(false, shared["used_fallback"])
    }

    @Test
    fun reversePromptFallsBackWhenPrimaryFails() {
        val shared = runReversePrompt(forceFail = true, llm = MockLlm(), fallbackLlm = MockLlm())
        assertEquals(true, shared["used_fallback"])
        assertTrue((shared["skill"] as String).contains("fallback"))
        assertEquals("accept", shared["review"])
    }

    @Test
    fun reverseCoursesBuildsModulesAndQuiz() {
        val shared = runReverseCourses(llm = MockLlm())
        val course = shared["course"] as kotlinx.serialization.json.JsonObject
        assertEquals(3, course.getValue("modules").jsonArray.size)
        assertTrue(course.getValue("quiz").jsonArray.isNotEmpty())
        @Suppress("UNCHECKED_CAST")
        assertEquals(3, (shared["lessons"] as List<*>).size)
    }

    @Test
    fun forewordCompilesJsonAndAcceptsDraft() = runTest {
        val shared = runForeword(llm = MockLlm())
        assertEquals("accept", shared["review"])
        assertTrue((shared["draft"] as String).contains("Signum"))
    }

    @Test
    fun reverseMindBuildsLabelledPersona() {
        val shared = runReverseMind(llm = MockLlm())
        val persona = shared["persona"] as String
        assertTrue(persona.contains("AI simulation"))
        assertTrue(persona.contains("andylamgot"))
        assertEquals("summarize", shared["decision"])
    }

    @Test
    fun rewardPaysAfterApproval() {
        val shared = runSigdaoReward(llm = MockLlm(), approver = ScriptedApprover("approve"))
        assertEquals(true, shared["verified"])
        assertEquals("paid-mock", shared["status"])
    }

    @Test
    fun rewardHoldsWhenRejected() {
        val shared = runSigdaoReward(llm = MockLlm(), approver = ScriptedApprover("reject"))
        assertEquals("held", shared["status"])
    }

    @Test
    fun rewardHoldsWhenEvidenceFails() {
        val shared = runSigdaoReward(
            evidence = "no proof attached",
            llm = MockLlm(),
            approver = ScriptedApprover("approve"),
        )
        assertEquals(false, shared["verified"])
        assertEquals("held", shared["status"])
    }
}
