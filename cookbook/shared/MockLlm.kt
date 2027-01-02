package io.flowmatic.cookbook

class MockLlm : LlmClient {
    override fun complete(system: String, user: String): String {
        val blob = "$system\n$user"
        return when {
            blob.contains("[task:rp-intent]") -> reversePromptIntent(user)
            blob.contains("[task:rp-reconstruct]") -> reversePromptReconstruct(user)
            blob.contains("[task:rp-review]") -> reversePromptReview(user)
            blob.contains("[task:rp-fallback]") -> reversePromptFallback(user)
            blob.contains("[task:course-map]") -> courseMap(user)
            blob.contains("[task:course-reduce]") -> courseReduce(user)
            blob.contains("[task:fw-plan]") -> forewordPlan(user)
            blob.contains("[task:fw-build]") -> forewordBuild(user)
            blob.contains("[task:fw-review]") -> forewordReview(user)
            blob.contains("[task:rm-decide]") -> reverseMindDecide(user)
            blob.contains("[task:rm-persona]") -> reverseMindPersona(user)
            blob.contains("[task:reward-verify]") -> rewardVerify(user)
            else -> "mock-answer: ${user.take(160)}"
        }
    }

    private fun reversePromptIntent(user: String): String {
        val code = user.lowercase()
        return when {
            "timeout" in code || "maxsteps" in code || "max_steps" in code ->
                "Add run guardrails that stop a cyclic workflow when a timeout or step cap is hit."
            "prep" in code && "exec" in code && "post" in code ->
                "Build a small workflow runtime where each node reads, computes, writes, and returns an action."
            else ->
                "Rebuild the behaviour shown in this snippet as a small, readable program."
        }
    }

    private fun reversePromptReconstruct(user: String): String {
        if (user.contains("force_fail=true")) {
            error("primary reconstruction model unavailable")
        }
        val intent = user.substringAfter("Intent:").substringBefore("Code:").trim()
        return """
            ### RECONSTRUCTED PROMPT
            $intent Keep the implementation small, with retries on the compute step and a clear action at the end.

            ### RECONSTRUCTED SKILL
            **Skill Name** — rebuild-from-snippet
            **Description** — Rebuild the behaviour implied by a code snippet.
            **Role** — Workflow engineer
            **Goal** — Produce a prompt and a skill that would recreate the snippet.
            **Context** — The input is a single snippet, not a full repository crawl.
            **Format** — Two markdown sections: reconstructed prompt, then reconstructed skill.
            **Key Requirements**
            1. Preserve the observed control flow.
            2. Name retries and fallbacks when the snippet shows them.
            **Constraints** — Do not invent files that are not in the snippet.
            **Self-QA Rubric** — Clarity, fidelity, reproducibility.
        """.trimIndent()
    }

    private fun reversePromptReview(user: String): String {
        val prompt = user.substringAfter("Prompt:").substringBefore("Skill:")
        val skill = user.substringAfter("Skill:")
        return if (prompt.isNotBlank() && skill.contains("Skill Name")) "accept" else "revise"
    }

    private fun reversePromptFallback(user: String): String {
        val intent = user.substringAfter("Intent:").substringBefore("Code:").trim()
            .ifBlank { "Rebuild the snippet as a small program." }
        return """
            ### RECONSTRUCTED PROMPT
            $intent Use a local fallback reconstruction.

            ### RECONSTRUCTED SKILL
            **Skill Name** — rebuild-from-snippet-fallback
            **Description** — Fallback reconstruction when the primary model fails.
            **Role** — Workflow engineer
            **Goal** — Still return a usable prompt and skill.
            **Context** — Primary reconstruction failed.
            **Format** — Two markdown sections.
            **Key Requirements**
            1. Keep the original intent.
            **Constraints** — Mark the result as a fallback.
            **Self-QA Rubric** — Completeness.
        """.trimIndent()
    }

    private fun courseMap(user: String): String {
        val path = user.substringAfter("Path:").substringBefore("\n").trim()
        val body = user.substringAfter("Content:").trim().lineSequence().firstOrNull { it.isNotBlank() } ?: path
        return """{"path":"$path","lesson":"$path: ${body.take(80).replace("\"", "'")}"}"""
    }

    private fun courseReduce(user: String): String = """
        {
          "title": "Flowmatic core in three modules",
          "modules": [
            {
              "name": "Nodes",
              "lessons": ["A node runs prep, exec, and post.", "Retries wrap exec."]
            },
            {
              "name": "Flows",
              "lessons": ["A flow follows action-labelled edges.", "A missing successor ends the run."]
            },
            {
              "name": "Guardrails",
              "lessons": ["Timeout and maxSteps stop a runaway run."]
            }
          ],
          "quiz": [
            {
              "question": "What ends a Flowmatic run?",
              "answer": "A missing successor for the action returned by post."
            }
          ]
        }
    """.trimIndent()

    private fun forewordPlan(user: String): String =
        "Plan: read the brief, draft a Signum dApp outline, then review it before any launch step."

    private fun forewordBuild(user: String): String {
        val brief = user.substringAfter("Brief:").trim()
        return "Draft dApp from brief: $brief. Includes a landing page outline and a Signum contract checklist. No network deploy."
    }

    private fun forewordReview(user: String): String {
        val draft = user.substringAfter("Draft:")
        return if (draft.contains("Signum") || draft.contains("dApp")) "accept" else "revise"
    }

    private fun reverseMindDecide(user: String): String {
        val observation = user.substringAfter("Observation:").trim()
        return if (observation.isBlank() || observation == "none") {
            """{"action":"fetch_profile","handle":"${user.substringAfter("Handle:").substringBefore("\n").trim()}"}"""
        } else if ("posts" !in observation.lowercase() && "event" !in observation.lowercase()) {
            """{"action":"fetch_posts","handle":"${user.substringAfter("Handle:").substringBefore("\n").trim()}"}"""
        } else {
            """{"action":"summarize"}"""
        }
    }

    private fun reverseMindPersona(user: String): String {
        val handle = user.substringAfter("Handle:").substringBefore("\n").trim()
        return """
            AI simulation — not the real person.
            Handle: $handle
            Public voice: inferred only from mock GitHub profile and events.
            Evidence: [INFERRED - VERIFY] mock public GitHub profile and events.
            Missing: X timeline ingest is not part of this example.
        """.trimIndent()
    }

    private fun rewardVerify(user: String): String {
        val evidence = user.substringAfter("Evidence:").lowercase()
        return if ("steps" in evidence || "contribution" in evidence || "logged" in evidence) {
            """{"verified":true,"reason":"Submitted evidence matches the stated task."}"""
        } else {
            """{"verified":false,"reason":"Evidence does not show the task was completed."}"""
        }
    }
}
