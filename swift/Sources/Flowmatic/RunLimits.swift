public struct RunLimits: Sendable, Equatable {
    public var timeout: Duration
    public var maxSteps: Int

    public init(timeout: Duration = .seconds(30), maxSteps: Int = 1_000) throws {
        guard maxSteps >= 1 else {
            throw FlowConfigurationError("maxSteps must be >= 1")
        }
        guard timeout > .zero else {
            throw FlowConfigurationError("timeout must be positive")
        }
        self.timeout = timeout
        self.maxSteps = maxSteps
    }

    public static let `default` = RunLimits(uncheckedTimeout: .seconds(30), maxSteps: 1_000)
    public static let unlimitedForTests = RunLimits(uncheckedTimeout: .seconds(300), maxSteps: 100_000)

    private init(uncheckedTimeout timeout: Duration, maxSteps: Int) {
        self.timeout = timeout
        self.maxSteps = maxSteps
    }
}
