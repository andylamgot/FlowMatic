@testable import Flowmatic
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

    func testParallelBatchFlowKeepsParamsAndRetriesIsolated() async throws {
        let paramsNode = try CaptureBatchParamsNode()
        let paramsFlow = try TwoItemParallelBatchFlow(start: paramsNode)
        try await paramsFlow.run(SharedStore())
        XCTAssertEqual(Set(paramsNode.observed.snapshot()), ["alpha->alpha", "beta->beta"])

        let retryNode = try BatchRetryNode()
        let retryFlow = try RetryParallelBatchFlow(start: retryNode)
        try await retryFlow.run(SharedStore())
        let rows = retryNode.seen.snapshot().sorted()
        XCTAssertEqual(rows.count, 6)
        for row in rows {
            let pair = row.split(separator: ":")[1].split(separator: "-", omittingEmptySubsequences: false)
            XCTAssertEqual(pair[0], pair[1].dropFirst(), row)
        }
    }

    func testSharedStoreWithLockKeepsConcurrentUpdates() async throws {
        let keys = (1...20).map { "k\($0)" }
        let shared = SharedStore()
        try await withThrowingTaskGroup(of: Void.self) { group in
            for key in keys {
                group.addTask {
                    try await Task.sleep(for: .milliseconds(5))
                    shared.withLock { values in
                        var results = values["results"] as? [String: Int] ?? [:]
                        results[key] = key.count
                        values["results"] = results
                    }
                }
            }
            try await group.waitForAll()
        }
        XCTAssertEqual((shared["results"] as? [String: Int])?.count, 20)
    }

    func testConcurrentNodeRunKeepsParamsIsolated() async throws {
        let node = try NodeRunWriter()
        try await withThrowingTaskGroup(of: (String, String?).self) { group in
            for index in 1...12 {
                group.addTask {
                    let tenant = "t\(index)"
                    let shared = SharedStore(["tenant": tenant])
                    try await node.run(shared)
                    return (tenant, shared.string("mark"))
                }
            }
            for try await (tenant, mark) in group {
                XCTAssertEqual(mark, tenant)
            }
        }
    }

    func testConcurrentRunWithParamsKeepsTenantsIsolated() async throws {
        let node = try ReadSeedNode()
        let flow = try Flow(start: node)
        try await withThrowingTaskGroup(of: (String, String?).self) { group in
            for index in 1...12 {
                group.addTask {
                    let tenant = "t\(index)"
                    let shared = SharedStore()
                    try await flow.run(shared, params: Params(["tenant": tenant]))
                    return (tenant, shared.string("seen"))
                }
            }
            for try await (tenant, seen) in group {
                XCTAssertEqual(seen, tenant)
            }
        }
    }

    func testNodeRunPersistsMutatedParams() async throws {
        let node = try AfterRunParamsNode()
        node.setParams(["seed": "keep"])
        try await node.run(SharedStore())
        XCTAssertEqual(node.params["seed"] as? String, "keep")
        XCTAssertEqual(node.params["mutated"] as? String, "yes")
    }

    func testParallelBatchFlowPostSeesLastBatchParams() async throws {
        let start = try KeyCaptureNode()
        let flow = try ParallelPostProbeFlow(start: start)
        flow.setParams(["tenant": "p"])
        let shared = SharedStore()
        try await flow.run(shared)
        XCTAssertEqual(shared.string("postFlow"), "tenant")
        XCTAssertEqual(shared.string("postStart"), "b")
        XCTAssertTrue(["a", "b"].contains(shared.string("last")))
    }

    func testNestedNodeRunUsesLocalParamsOutsideAFlow() async throws {
        let inner = try NestedInnerNode()
        inner.setParams(["seed": "inner-seed"])
        let outer = try NestedOuterNode(inner: inner)
        let shared = SharedStore()
        try await outer.run(shared)
        XCTAssertEqual(shared.string("innerSeen"), "inner-seed,mutated")
        XCTAssertEqual(shared.string("innerAfter"), "inner,seed")
        XCTAssertEqual(inner.params["seed"] as? String, "inner-seed")
        XCTAssertEqual(inner.params["inner"] as? String, "mutated")
    }

    func testNestedNodeRunInsideFlowUsesRunParams() async throws {
        let inner = try NestedInnerNode()
        inner.setParams(["seed": "inner-seed"])
        let outer = try NestedOuterNode(inner: inner)
        let shared = SharedStore()
        try await Flow(start: outer).run(shared)
        XCTAssertEqual(shared.string("innerSeen"), "mutated")
        XCTAssertEqual(inner.params["seed"] as? String, "inner-seed")
        XCTAssertNil(inner.params["inner"])
    }

    func testParallelBatchFlowPostMatchesSequentialVisitedParams() async throws {
        let sequential = try await branchPostParams(parallel: false)
        let parallel = try await branchPostParams(parallel: true)
        XCTAssertEqual(sequential.left, "left")
        XCTAssertEqual(sequential.right, "right")
        XCTAssertEqual(parallel.left, sequential.left)
        XCTAssertEqual(parallel.right, sequential.right)

        let sequentialNested = try await nestedPostParams(parallel: false)
        let parallelNested = try await nestedPostParams(parallel: true)
        XCTAssertEqual(sequentialNested, "b")
        XCTAssertEqual(parallelNested, sequentialNested)
    }

    private func branchPostParams(parallel: Bool) async throws -> (left: String?, right: String?) {
        let branch = try BranchKeyNode()
        let left = try CaptureKeyNode(label: "left")
        let right = try CaptureKeyNode(label: "right")
        branch.on("left", left)
        branch.on("right", right)
        let flow: Flow
        if parallel {
            flow = try BranchParallelBatchFlow(start: branch, left: left, right: right)
        } else {
            flow = try BranchSequentialBatchFlow(start: branch, left: left, right: right)
        }
        flow.setParams(["tenant": "t"])
        let shared = SharedStore()
        try await flow.run(shared)
        return (shared.string("postLeft"), shared.string("postRight"))
    }

    private func nestedPostParams(parallel: Bool) async throws -> String? {
        let innerStart = try CaptureKeyNode(label: "inner")
        let inner = try Flow(start: innerStart)
        let flow: Flow
        if parallel {
            flow = try NestedParallelBatchFlow(start: inner, innerStart: innerStart)
        } else {
            flow = try NestedSequentialBatchFlow(start: inner, innerStart: innerStart)
        }
        flow.setParams(["tenant": "t"])
        let shared = SharedStore()
        try await flow.run(shared)
        return shared.string("postInner")
    }
}

final class StringList: Sendable {
    private let values = Mutex<[String]>([])
    func append(_ value: String) { values.withLock { $0.append(value) } }
    func snapshot() -> [String] { values.withLock { $0 } }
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
        let raw = execRes as? BatchResults
        shared["results"] = raw?.compactMap { $0 as? String } ?? []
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

private final class CaptureBatchParamsNode: Node, @unchecked Sendable {
    let observed = StringList()

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let first = params["key"] as? String ?? "<nil>"
        try await Task.sleep(for: .milliseconds(30))
        let second = params["key"] as? String ?? "<nil>"
        observed.append("\(first)->\(second)")
        return nil
    }
}

private final class TwoItemParallelBatchFlow: ParallelBatchFlow, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "alpha"]), Params(["key": "beta"])])
    }
}

private final class BatchRetryNode: Node, @unchecked Sendable {
    let seen = StringList()

    init() throws {
        try super.init(maxRetries: 3)
    }

    override init(maxRetries: Int = 1, wait: Duration = .zero) throws {
        try super.init(maxRetries: maxRetries, wait: wait)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        params["key"] as? String
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let key = prepRes as? String ?? "?"
        let first = curRetry
        try await Task.sleep(for: .milliseconds(20))
        let second = curRetry
        seen.append("\(key):\(first)->\(second)")
        throw FlowmaticError("fail \(key)")
    }

    override func execFallback(_ prepRes: (any Sendable)?, error: Error) async throws -> (any Sendable)? {
        "fallback"
    }
}

private final class RetryParallelBatchFlow: ParallelBatchFlow, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "A"]), Params(["key": "B"])])
    }
}

private final class NodeRunWriter: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let tenant = shared.string("tenant") ?? "?"
        params["mark"] = tenant
        try await Task.sleep(for: .milliseconds(20))
        shared["mark"] = params["mark"] as? String
        return nil
    }
}

private final class ReadSeedNode: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        try await Task.sleep(for: .milliseconds(10))
        shared["seen"] = params["tenant"] as? String
        return nil
    }
}

private final class AfterRunParamsNode: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        params["mutated"] = "yes"
        return nil
    }
}

private final class NestedInnerNode: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        params["inner"] = "mutated"
        let seed = params["seed"] as? String
        let inner = params["inner"] as? String ?? ""
        shared["innerSeen"] = [seed, inner].compactMap { $0 }.joined(separator: ",")
        return nil
    }
}

private final class NestedOuterNode: Node, @unchecked Sendable {
    let inner: Node

    init(inner: Node) throws {
        self.inner = inner
        try super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        _ = try await inner.run(shared)
        shared["innerAfter"] = inner.params.snapshot().keys.sorted().joined(separator: ",")
        return nil
    }
}

private final class BranchKeyNode: Node, @unchecked Sendable {
    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        params["key"] as? String
    }
}

private final class CaptureKeyNode: Node, @unchecked Sendable {
    let label: String

    init(label: String) throws {
        self.label = label
        try super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared[label] = params["key"] as? String
        return nil
    }
}

private final class BranchSequentialBatchFlow: BatchFlow, @unchecked Sendable {
    let left: Node
    let right: Node

    init(start: Node, left: Node, right: Node) throws {
        self.left = left
        self.right = right
        try super.init(start: start)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "left"]), Params(["key": "right"])])
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["postLeft"] = left.params["key"] as? String
        shared["postRight"] = right.params["key"] as? String
        return nil
    }
}

private final class BranchParallelBatchFlow: ParallelBatchFlow, @unchecked Sendable {
    let left: Node
    let right: Node

    init(start: Node, left: Node, right: Node) throws {
        self.left = left
        self.right = right
        try super.init(start: start)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "left"]), Params(["key": "right"])])
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["postLeft"] = left.params["key"] as? String
        shared["postRight"] = right.params["key"] as? String
        return nil
    }
}

private final class NestedSequentialBatchFlow: BatchFlow, @unchecked Sendable {
    let innerStart: Node

    init(start: Node, innerStart: Node) throws {
        self.innerStart = innerStart
        try super.init(start: start)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "a"]), Params(["key": "b"])])
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["postInner"] = innerStart.params["key"] as? String
        return nil
    }
}

private final class NestedParallelBatchFlow: ParallelBatchFlow, @unchecked Sendable {
    let innerStart: Node

    init(start: Node, innerStart: Node) throws {
        self.innerStart = innerStart
        try super.init(start: start)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "a"]), Params(["key": "b"])])
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["postInner"] = innerStart.params["key"] as? String
        return nil
    }
}

private final class KeyCaptureNode: Node, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["last"] = params["key"] as? String
        return nil
    }
}

private final class ParallelPostProbeFlow: ParallelBatchFlow, @unchecked Sendable {
    let start: Node

    init(start: Node) throws {
        self.start = start
        try super.init(start: start)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList([Params(["key": "a"]), Params(["key": "b"])])
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["postFlow"] = params.snapshot().keys.sorted().joined(separator: ",")
        shared["postStart"] = start.params["key"] as? String
        return nil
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
