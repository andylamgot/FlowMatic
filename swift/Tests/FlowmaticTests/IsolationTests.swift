import Flowmatic
import Synchronization
import XCTest

final class IsolationTests: XCTestCase {
    func testParallelRetriesAreIsolatedPerItem() async throws {
        let node = try ParallelAlwaysFail()
        do {
            try await node.run(SharedStore())
            XCTFail("expected failure")
        } catch {
            XCTAssertEqual(node.attempts.snapshot(), [0, 1, 2])
            XCTAssertEqual(node.seen.snapshot(), [0, 1, 2])
        }
    }

    func testParallelFlakyItemsRetryIndependently() async throws {
        let node = try ParallelFlaky()
        let shared = SharedStore()
        try await node.run(shared)
        XCTAssertEqual(shared["results"] as? [String], ["A", "B"])
        XCTAssertEqual(node.calls.snapshot("A"), [0, 1])
        XCTAssertEqual(node.calls.snapshot("B"), [0, 1, 2])
    }

    func testConcurrentTenantsDoNotLeakSharedState() async throws {
        try await withThrowingTaskGroup(of: (Int, String?).self) { group in
            for index in 1...20 {
                group.addTask {
                    let shared = SharedStore()
                    let local = WriterNode(tenant: "t\(index)")
                    try await Flow(start: local).run(shared)
                    return (index, shared.string("tenant"))
                }
            }
            for try await (index, tenant) in group {
                XCTAssertEqual(tenant, "t\(index)")
            }
        }

        let compiled = try compiler().compile(
            #"{"start_node_id":"echo","nodes":[{"id":"echo","type":"Echo"}],"edges":[{"source":"echo","action":"SUCCESS","target":null}]}"#
        )
        try await withThrowingTaskGroup(of: (Int, String?, Int?).self) { group in
            for index in 1...16 {
                group.addTask {
                    let shared = SharedStore(["tenant": "tenant-\(index)", "value": index])
                    try await compiled.flow.run(shared)
                    return (index, shared.string("tenant"), shared.int("echo"))
                }
            }
            for try await (index, tenant, echo) in group {
                XCTAssertEqual(tenant, "tenant-\(index)")
                XCTAssertEqual(echo, index)
            }
        }
    }

    func testConcurrentCompiledFlowKeepsParamsIsolated() async throws {
        let compiled = try compiler().compile(
            #"{"start_node_id":"echo","nodes":[{"id":"echo","type":"Echo"}],"edges":[{"source":"echo","action":"SUCCESS","target":null}]}"#
        )
        compiled.flow.setParams(["tenant": "seed"])
        try await withThrowingTaskGroup(of: String?.self) { group in
            for index in 1...12 {
                group.addTask {
                    let shared = SharedStore(["value": index, "tenant": "tenant-\(index)"])
                    try await compiled.flow.run(shared)
                    return compiled.nodes["echo"]?.params["tenant"] as? String
                }
            }
            for try await leftover in group {
                XCTAssertNil(leftover)
            }
        }
    }
}

final class IntList: Sendable {
    private let values = Mutex<[Int]>([])
    func append(_ value: Int) { values.withLock { $0.append(value) } }
    func snapshot() -> [Int] { values.withLock { $0 } }
}

final class CallMap: Sendable {
    private let values: Mutex<[String: [Int]]>
    init(_ keys: [String]) {
        var initial: [String: [Int]] = [:]
        for key in keys { initial[key] = [] }
        values = Mutex(initial)
    }
    func append(_ key: String, _ value: Int) {
        values.withLock { $0[key, default: []].append(value) }
    }
    func count(_ key: String) -> Int {
        values.withLock { $0[key]?.count ?? 0 }
    }
    func snapshot(_ key: String) -> [Int] {
        values.withLock { $0[key] ?? [] }
    }
}

private final class ParallelAlwaysFail: ParallelBatchNode, @unchecked Sendable {
    let attempts = IntList()
    let seen = IntList()

    init() throws {
        try super.init(maxRetries: 3)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList(["bad", "late"])
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        if prepRes as? String == "late" {
            try await Task.sleep(for: .milliseconds(50))
            return "ok"
        }
        let number = curRetry
        attempts.append(number)
        if number == 2 {
            try await Task.sleep(for: .milliseconds(10))
        }
        seen.append(curRetry)
        throw FlowmaticError("bad")
    }
}

private final class ParallelFlaky: ParallelBatchNode, @unchecked Sendable {
    let plan: [String: [(UInt64, Bool)]] = [
        "A": [(50, false), (0, true)],
        "B": [(10, false), (10, false), (20, true)],
    ]
    let calls = CallMap(["A", "B"])

    init() throws {
        try super.init(maxRetries: 3)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList(["A", "B"])
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let item = prepRes as! String
        let step = plan[item]![calls.count(item)]
        try await Task.sleep(for: .milliseconds(step.0))
        calls.append(item, curRetry)
        if !step.1 {
            throw FlowmaticError(item)
        }
        return item
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        let raw = execRes as? [any Sendable] ?? []
        shared["results"] = raw.compactMap { $0 as? String }
        return nil
    }
}

private final class WriterNode: Node, @unchecked Sendable {
    let tenant: String
    init(tenant: String) {
        self.tenant = tenant
        try! super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["tenant"] = tenant
        return nil
    }
}

final class EchoNode: Node, @unchecked Sendable {

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["echo"] = shared["value"]
        return "SUCCESS"
    }
}

func compiler() throws -> WorkflowCompiler {
    let registry = NodeRegistry()
    try registry.register("Echo") { _ in try EchoNode() }
    try registry.register("CloudLLM") { spec in
        try CloudLLMNode(model: spec.string("model") ?? "gpt-4o")
    }
    try registry.register("LocalLLM") { _ in try LocalLLMNode() }
    return WorkflowCompiler(registry: registry)
}

final class CloudLLMNode: Node, @unchecked Sendable {
    let model: String
    init(model: String) throws {
        self.model = model
        try super.init()
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        if shared.bool("force_fail") == true {
            return "FAIL"
        }
        shared["provider"] = "cloud"
        shared["answer"] = "cloud:\(model):\(shared.string("prompt") ?? "")"
        return "SUCCESS"
    }
}

final class LocalLLMNode: Node, @unchecked Sendable {

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["provider"] = "local"
        shared["answer"] = "local:\(shared.string("prompt") ?? "")"
        return "SUCCESS"
    }
}
