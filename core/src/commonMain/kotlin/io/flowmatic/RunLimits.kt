package io.flowmatic

import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds

/**
 * Per-run cost guardrails. Defaults keep cyclic or runaway flows from
 * consuming unbounded Worker CPU or wall time.
 */
data class RunLimits(
    val timeout: Duration = 30.seconds,
    val maxSteps: Int = 1_000,
) {
    init {
        require(maxSteps >= 1) { "maxSteps must be >= 1" }
        require(timeout.isPositive()) { "timeout must be positive" }
    }

    companion object {
        val Default = RunLimits()
        val UnlimitedForTests = RunLimits(timeout = 300.seconds, maxSteps = 100_000)
    }
}
