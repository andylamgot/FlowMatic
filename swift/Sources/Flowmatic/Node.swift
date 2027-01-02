open class Node: @unchecked Sendable {
    public let maxRetries: Int
    public let wait: Duration

    private let successors: Mutex<[String: Node]>
    private let localParams: Params

    public init(maxRetries: Int = 1, wait: Duration = .zero) throws {
        guard maxRetries >= 1 else {
            throw FlowConfigurationError("maxRetries must be >= 1")
        }
        self.maxRetries = maxRetries
        self.wait = wait
        self.successors = Mutex([:])
        self.localParams = Params()
    }

    public var params: Params {
        if let table = Runtime.currentParamsOrNil() {
            if Runtime.currentRunOrNil() != nil || table.contains(self) {
                return table.params(of: self)
            }
        }
        return localParams
    }

    public var curRetry: Int {
        Runtime.currentRetry()
    }

    public func setParams(_ params: Params?) {
        let copied = (params ?? Params()).copy()
        if let table = Runtime.currentParamsOrNil(),
           Runtime.currentRunOrNil() != nil || table.contains(self) {
            table.setParams(self, copied)
        } else {
            let snapshot = copied.snapshot()
            for key in localParams.snapshot().keys {
                localParams[key] = nil
            }
            for (key, value) in snapshot {
                localParams[key] = value
            }
        }
    }

    public func setParams(_ params: [String: any Sendable]?) {
        setParams(params.map(Params.init))
    }

    @discardableResult
    public func next(_ node: Node, action: String = "default") -> Node {
        successors.withLock { $0[action] = node }
        return node
    }

    @discardableResult
    public func then(_ node: Node) -> Node {
        next(node)
    }

    @discardableResult
    public func on(_ action: String, _ node: Node) -> Node {
        next(node, action: action)
    }

    func successor(for action: String?) -> Node? {
        let key = action ?? "default"
        return successors.withLock { $0[key] }
    }

    open func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        nil
    }

    open func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        nil
    }

    open func execFallback(_ prepRes: (any Sendable)?, error: Error) async throws -> (any Sendable)? {
        throw error
    }

    open func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        nil
    }

    func execInternal(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        var lastError: Error?
        for attempt in 0..<maxRetries {
            Runtime.setRetry(attempt)
            do {
                return try await exec(prepRes)
            } catch {
                lastError = error
                if attempt == maxRetries - 1 {
                    return try await execFallback(prepRes, error: error)
                }
                if wait > .zero {
                    try await Task.sleep(for: wait)
                }
            }
        }
        throw lastError ?? FlowmaticError("exec failed without an exception")
    }

    func runInternal(_ shared: SharedStore) async throws -> String? {
        let prepRes = try await prep(shared)
        let execRes = try await execInternal(prepRes)
        return try await post(shared, prepRes: prepRes, execRes: execRes)
    }

    @discardableResult
    public func run(_ shared: SharedStore) async throws -> String? {
        if Runtime.currentRunOrNil() != nil {
            return try await Runtime.withRetrySlot {
                try await runInternal(shared)
            }
        }
        if Runtime.currentParamsOrNil() != nil {
            return try await Runtime.$params.withValue(nil) {
                try await Runtime.withFreshRetry {
                    try await runInternal(shared)
                }
            }
        }
        let table = ParamsTable()
        table.setParams(self, localParams)
        do {
            let action = try await Runtime.$params.withValue(table) {
                try await Runtime.withRetrySlot {
                    try await runInternal(shared)
                }
            }
            replaceLocalParams(table.params(of: self))
            return action
        } catch {
            replaceLocalParams(table.params(of: self))
            throw error
        }
    }

    private func replaceLocalParams(_ params: Params) {
        let snapshot = params.snapshot()
        for key in localParams.snapshot().keys {
            localParams[key] = nil
        }
        for (key, value) in snapshot {
            localParams[key] = value
        }
    }

    func seedRunParams() {
        Runtime.currentParamsOrNil()?.setParams(self, localParams)
    }

    func seedRunParams(_ params: Params) {
        Runtime.currentParamsOrNil()?.setParams(self, params)
    }
}
