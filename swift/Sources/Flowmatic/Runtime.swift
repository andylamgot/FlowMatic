import Synchronization

final class RetrySlot: Sendable {
    private let value: Mutex<Int>

    init(_ value: Int = 0) {
        self.value = Mutex(value)
    }

    var current: Int {
        value.withLock { $0 }
    }

    func set(_ newValue: Int) {
        value.withLock { $0 = newValue }
    }
}

final class ParamsTable: Sendable {
    private let paramsByNode: Mutex<[ObjectIdentifier: Params]>

    init() {
        self.paramsByNode = Mutex([:])
    }

    func params(of node: Node) -> Params {
        paramsByNode.withLock { table in
            let key = ObjectIdentifier(node)
            if let existing = table[key] {
                return existing
            }
            let created = Params()
            table[key] = created
            return created
        }
    }

    func setParams(_ node: Node, _ params: Params) {
        paramsByNode.withLock { $0[ObjectIdentifier(node)] = params.copy() }
    }
}

final class RunContext: Sendable {
    let limits: RunLimits
    private let startedAt: ContinuousClock.Instant
    private let steps: Mutex<Int>

    init(limits: RunLimits) {
        self.limits = limits
        self.startedAt = ContinuousClock.now
        self.steps = Mutex(0)
    }

    func recordStep() throws {
        let next = steps.withLock { current -> Int in
            current += 1
            return current
        }
        if next > limits.maxSteps {
            throw MaxStepsExceededError(
                "Flow exceeded maxSteps=\(limits.maxSteps); a cyclic or runaway graph was stopped"
            )
        }
        let elapsed = startedAt.duration(to: ContinuousClock.now)
        if elapsed > limits.timeout {
            throw FlowTimeoutError(
                "Flow exceeded timeout of \(limits.timeout) after \(elapsed)"
            )
        }
    }
}

enum Runtime {
    @TaskLocal static var run: RunContext?
    @TaskLocal static var retry: RetrySlot?
    @TaskLocal static var params: ParamsTable?

    static func currentRunOrNil() -> RunContext? { run }

    static func currentParamsOrNil() -> ParamsTable? { params }

    static func currentRetry() -> Int {
        retry?.current ?? 0
    }

    static func setRetry(_ value: Int) {
        retry?.set(value)
    }

    static func withFreshRetry<T: Sendable>(
        _ body: @Sendable () async throws -> T
    ) async rethrows -> T {
        try await $retry.withValue(RetrySlot(0)) {
            try await body()
        }
    }

    static func withRetrySlot<T: Sendable>(
        _ body: @Sendable () async throws -> T
    ) async rethrows -> T {
        if retry != nil {
            return try await body()
        }
        return try await $retry.withValue(RetrySlot(0)) {
            try await body()
        }
    }

    static func withFreshBatchContext<T: Sendable>(
        _ body: @Sendable () async throws -> T
    ) async rethrows -> T {
        try await $params.withValue(ParamsTable()) {
            try await $retry.withValue(RetrySlot(0)) {
                try await body()
            }
        }
    }
}
