@testable import Flowmatic
import XCTest

final class CoreTests: XCTestCase {
    func testSequenceAndBranching() async throws {
        let shared = SharedStore()
        let start = NumberNode(5)
        let check = try CheckPositiveNode()
        let addPositive = AddNode(10)
        let addNegative = AddNode(-20)
        start.then(check)
        check.on("positive", addPositive)
        check.on("negative", addNegative)

        let last = try await Flow(start: start).run(shared)
        XCTAssertEqual(shared.int("current"), 15)
        XCTAssertNil(last)
    }

    func testNestedFlowPropagatesAction() async throws {
        let shared = SharedStore()
        let innerStart = NumberNode(100)
        let innerEnd = SignalNode("inner_done")
        innerStart.then(innerEnd)
        let inner = try Flow(start: innerStart)
        let pathB = PathNode("B")
        inner.on("inner_done", pathB)
        let last = try await Flow(start: inner).run(shared)
        XCTAssertEqual(shared.string("path"), "B")
        XCTAssertNil(last)
    }

    func testRetriesThenFallback() async throws {
        let node = try FallbackNode(shouldFail: true, maxRetries: 3)
        let shared = SharedStore()
        try await node.run(shared)
        XCTAssertEqual(node.attempts.current, 3)
        XCTAssertEqual(shared.string("result"), "fallback")
    }

    func testMaxRetriesBelowOneRejected() {
        XCTAssertThrowsError(try Node(maxRetries: 0)) { error in
            XCTAssertEqual((error as? FlowConfigurationError)?.message, "maxRetries must be >= 1")
        }
        XCTAssertThrowsError(try Node(maxRetries: -1))
    }

    func testMissingStartNodeRejected() async {
        do {
            _ = try await Flow().run(SharedStore())
            XCTFail("expected missing start")
        } catch let error as FlowConfigurationError {
            XCTAssertEqual(error.message, "Flow has no start node")
        } catch {
            XCTFail("unexpected \(error)")
        }
    }

    func testBatchNodeTreatsNullPrepAsEmpty() async throws {
        let node = try NullPrepBatchNode()
        let shared = SharedStore()
        try await node.run(shared)
        let results = shared["results"] as? BatchResults
        XCTAssertEqual(results?.count, 0)
    }

    func testParallelBatchTreatsNullPrepAsEmpty() async throws {
        let node = try NullPrepParallelNode()
        let shared = SharedStore()
        try await node.run(shared)
        let results = shared["results"] as? BatchResults
        XCTAssertEqual(results?.count, 0)
    }

    func testBatchNodesPreserveNilExecResults() async throws {
        let sequential = try NilResultBatchNode()
        let sequentialShared = SharedStore()
        try await sequential.run(sequentialShared)
        let sequentialResults = sequentialShared["results"] as? BatchResults
        XCTAssertEqual(sequentialResults?.count, 1)
        XCTAssertEqual(sequentialResults?.values.count, 1)
        if let first = sequentialResults?.values.first {
            XCTAssertNil(first)
        } else {
            XCTFail("missing sequential batch result")
        }

        let parallel = try NilResultParallelNode()
        let parallelShared = SharedStore()
        try await parallel.run(parallelShared)
        let parallelResults = parallelShared["results"] as? BatchResults
        XCTAssertEqual(parallelResults?.count, 1)
        if let first = parallelResults?.values.first {
            XCTAssertNil(first)
        } else {
            XCTFail("missing parallel batch result")
        }
    }

    func testSetParamsCopiesInput() throws {
        let node = try Node()
        let params = Params(["k": "v"])
        node.setParams(params)
        params["k"] = "mutated"
        XCTAssertEqual(node.params["k"] as? String, "v")
    }

    func testParamsDoNotLeakAcrossNodesOrRuns() async throws {
        let mutator = try MutatorNode()
        let reader = try ReaderNode()
        mutator.then(reader)
        let flow = try Flow(start: mutator)
        flow.setParams(["id": 1])
        let shared = SharedStore()
        try await flow.run(shared)
        let later = shared["later"] as? [String: any Sendable]
        XCTAssertEqual(later?["id"] as? Int, 1)
        XCTAssertNil(later?["seen"])
        XCTAssertEqual(flow.params["id"] as? Int, 1)

        let capture = try CaptureNode()
        let reuse = try Flow(start: capture)
        let reuseShared = SharedStore()
        reuse.setParams(["run": 1])
        try await reuse.run(reuseShared)
        reuse.setParams(["run": 2])
        try await reuse.run(reuseShared)
        let runs = reuseShared["runs"] as? [[String: Int]]
        XCTAssertEqual(runs, [["run": 1], ["run": 2]])
        XCTAssertTrue(capture.params.isEmpty)
    }

    func testUnknownActionDoesNotFollowDefaultEdge() async throws {
        let start = try NopeNode()
        let after = try AfterNode()
        start.then(after)
        let shared = SharedStore()
        let last = try await Flow(start: start).run(shared)
        XCTAssertEqual(last, "nope")
        XCTAssertNil(shared["after"])
    }

    func testWaitBetweenRetries() async throws {
        let node = try FlakyWaitNode()
        let started = ContinuousClock.now
        try await node.run(SharedStore())
        let elapsed = started.duration(to: .now)
        XCTAssertEqual(node.attempts.current, 2)
        XCTAssertGreaterThanOrEqual(elapsed, .milliseconds(40))
    }
}

private final class NumberNode: Node, @unchecked Sendable {
    let number: Int
    init(_ number: Int) {
        self.number = number
        try! super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["current"] = number
        return nil
    }
}

private final class AddNode: Node, @unchecked Sendable {
    let number: Int
    init(_ number: Int) {
        self.number = number
        try! super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["current"] = (shared.int("current") ?? 0) + number
        return nil
    }
}

private final class CheckPositiveNode: Node, @unchecked Sendable {

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        (shared.int("current") ?? 0) >= 0 ? "positive" : "negative"
    }
}

private final class SignalNode: Node, @unchecked Sendable {
    let signal: String
    init(_ signal: String) {
        self.signal = signal
        try! super.init()
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        signal
    }
}

private final class PathNode: Node, @unchecked Sendable {
    let path: String
    init(_ path: String) {
        self.path = path
        try! super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["path"] = path
        return nil
    }
}

final class Counter: Sendable {
    private let value = Mutex(0)
    var current: Int { value.withLock { $0 } }
    func increment() { value.withLock { $0 += 1 } }
}

private final class FallbackNode: Node, @unchecked Sendable {
    let shouldFail: Bool
    let attempts = Counter()

    init(shouldFail: Bool, maxRetries: Int) throws {
        self.shouldFail = shouldFail
        try super.init(maxRetries: maxRetries)
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        attempts.increment()
        if shouldFail {
            throw FlowmaticError("Intentional failure")
        }
        return "success"
    }

    override func execFallback(_ prepRes: (any Sendable)?, error: Error) async throws -> (any Sendable)? {
        "fallback"
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["result"] = execRes as? String
        return nil
    }
}

private final class NilResultBatchNode: BatchNode, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList(["x"])
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        nil
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["results"] = execRes
        return nil
    }
}

private final class NilResultParallelNode: ParallelBatchNode, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        BatchList(["x"])
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        nil
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["results"] = execRes
        return nil
    }
}

private final class NullPrepBatchNode: BatchNode, @unchecked Sendable {

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        prepRes
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["results"] = execRes
        return nil
    }
}

private final class NullPrepParallelNode: ParallelBatchNode, @unchecked Sendable {

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        prepRes
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared["results"] = execRes
        return nil
    }
}

private final class MutatorNode: Node, @unchecked Sendable {

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        params["seen"] = "mutator"
        return nil
    }
}

private final class ReaderNode: Node, @unchecked Sendable {

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["later"] = params.snapshot()
        return nil
    }
}

private final class CaptureNode: Node, @unchecked Sendable {

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        var runs = shared["runs"] as? [[String: Int]] ?? []
        var row: [String: Int] = [:]
        if let run = params["run"] as? Int {
            row["run"] = run
        }
        runs.append(row)
        shared["runs"] = runs
        return nil
    }
}

private final class NopeNode: Node, @unchecked Sendable {

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        "nope"
    }
}

private final class AfterNode: Node, @unchecked Sendable {

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["after"] = true
        return nil
    }
}

private final class FlakyWaitNode: Node, @unchecked Sendable {
    let attempts = Counter()

    init() throws {
        try super.init(maxRetries: 2, wait: .milliseconds(50))
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        attempts.increment()
        if attempts.current == 1 {
            throw FlowmaticError("once")
        }
        return "ok"
    }
}
