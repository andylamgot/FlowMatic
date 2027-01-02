open class Flow: Node, @unchecked Sendable {
    private let limitsBox: Mutex<RunLimits>
    private let startNodeBox: Mutex<Node?>

    public var limits: RunLimits {
        get { limitsBox.withLock { $0 } }
        set { limitsBox.withLock { $0 = newValue } }
    }

    public var startNode: Node? {
        startNodeBox.withLock { $0 }
    }

    public init(start: Node? = nil, limits: RunLimits = .default) throws {
        self.limitsBox = Mutex(limits)
        self.startNodeBox = Mutex(start)
        try super.init()
    }

    @discardableResult
    public func start(_ start: Node) -> Node {
        startNodeBox.withLock { $0 = start }
        return start
    }

    public func getNextNode(_ current: Node, action: String?) -> Node? {
        current.successor(for: action)
    }

    func orchestrate(_ shared: SharedStore, params: Params? = nil) async throws -> String? {
        guard let start = startNode else {
            throw FlowConfigurationError("Flow has no start node")
        }
        let merged = params ?? self.params
        var current: Node? = start
        var lastAction: String?
        guard let run = Runtime.currentRunOrNil() else {
            throw FlowmaticError("No Flowmatic run is active; params and curRetry are only valid during run()")
        }
        while let node = current {
            try run.recordStep()
            node.setParams(merged)
            lastAction = try await node.runInternal(shared)
            current = getNextNode(node, action: lastAction)
        }
        return lastAction
    }

    override func runInternal(_ shared: SharedStore) async throws -> String? {
        let prepRes = try await prep(shared)
        let orchRes = try await orchestrate(shared)
        return try await post(shared, prepRes: prepRes, execRes: orchRes)
    }

    override open func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        execRes as? String
    }

    @discardableResult
    public override func run(_ shared: SharedStore) async throws -> String? {
        try await run(shared, limits: limits)
    }

    @discardableResult
    public func run(_ shared: SharedStore, limits: RunLimits) async throws -> String? {
        if Runtime.currentRunOrNil() != nil {
            return try await runInternal(shared)
        }
        return try await run(shared, limits: limits, params: nil)
    }

    @discardableResult
    public func run(_ shared: SharedStore, params: Params) async throws -> String? {
        try await run(shared, limits: limits, params: params)
    }

    @discardableResult
    public func run(_ shared: SharedStore, limits: RunLimits, params: Params?) async throws -> String? {
        if Runtime.currentRunOrNil() != nil {
            return try await runInternal(shared)
        }
        let context = RunContext(limits: limits)
        let table = ParamsTable()
        return try await withTimeout(limits.timeout) {
            try await Runtime.$run.withValue(context) {
                try await Runtime.$params.withValue(table) {
                    try await Runtime.$retry.withValue(RetrySlot(0)) {
                        if let params {
                            self.seedRunParams(params)
                        } else {
                            self.seedRunParams()
                        }
                        return try await self.runInternal(shared)
                    }
                }
            }
        }
    }
}

open class BatchFlow: Flow, @unchecked Sendable {
    override func runInternal(_ shared: SharedStore) async throws -> String? {
        let prepRes = try await prep(shared)
        let batches = try asParamBatches(prepRes)
        for batchParams in batches {
            let merged = params.merging(batchParams)
            _ = try await orchestrate(shared, params: merged)
        }
        return try await post(shared, prepRes: prepRes, execRes: nil)
    }
}

open class ParallelBatchFlow: Flow, @unchecked Sendable {
    override func runInternal(_ shared: SharedStore) async throws -> String? {
        let prepRes = try await prep(shared)
        let batches = try asParamBatches(prepRes)
        let tables = try await withThrowingTaskGroup(of: (Int, ParamsTable).self) { group in
            for (index, batchParams) in batches.enumerated() {
                let merged = params.merging(batchParams)
                group.addTask {
                    try await Runtime.withFreshBatchContext {
                        _ = try await self.orchestrate(shared, params: merged)
                        guard let table = Runtime.currentParamsOrNil() else {
                            throw FlowmaticError("No Flowmatic params table is active")
                        }
                        return (index, table)
                    }
                }
            }
            var collected: [Int: ParamsTable] = [:]
            for try await (index, table) in group {
                collected[index] = table
            }
            return collected
        }
        if let parent = Runtime.currentParamsOrNil() {
            for index in batches.indices {
                guard let table = tables[index] else { continue }
                for (node, batchParams) in table.assignedParams() {
                    parent.setParams(node, batchParams)
                }
            }
        }
        return try await post(shared, prepRes: prepRes, execRes: nil)
    }
}

func withTimeout<T: Sendable>(
    _ timeout: Duration,
    operation: @escaping @Sendable () async throws -> T
) async throws -> T {
    try await withThrowingTaskGroup(of: T.self) { group in
        group.addTask {
            try await operation()
        }
        group.addTask {
            try await Task.sleep(for: timeout)
            throw FlowTimeoutError("Flow exceeded timeout of \(timeout)")
        }
        let result = try await group.next()!
        group.cancelAll()
        return result
    }
}
