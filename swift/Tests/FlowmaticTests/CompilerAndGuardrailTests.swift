import Flowmatic
import FlowmaticExamples
import XCTest

final class CompilerAndGuardrailTests: XCTestCase {
    func testJsonCompilerBuildsRunnableFlowAndNullTargetEndsRun() async throws {
        let compiled = try compiler().compile(
            """
            {"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
            """
        )
        let shared = SharedStore(["prompt": "hello", "force_fail": true])
        let last = try await compiled.flow.run(shared)
        XCTAssertEqual(last, "SUCCESS")
        XCTAssertEqual(shared.string("provider"), "local")
        XCTAssertEqual((compiled.nodes["primary_cloud_ai"] as? CloudLLMNode)?.model, "gpt-4o")
    }

    func testJsonCompilerRejectsMissingStartDanglingEdgeAndUnknownType() throws {
        let compiler = try compiler()

        XCTAssertThrowsError(try compiler.compile(#"{"nodes":[{"id":"a","type":"Echo"}],"edges":[]}"#)) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("start_node_id") == true)
        }

        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":"missing","nodes":[{"id":"a","type":"Echo"}],"edges":[]}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("does not match any node") == true)
        }

        XCTAssertThrowsError(
            try compiler.compile(
                #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":[{"source":"a","action":"SUCCESS","target":"ghost"}]}"#
            )
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("Dangling edge") == true)
        }

        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":"a","nodes":[{"id":"a","type":"Nope"}],"edges":[]}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("Unknown node type") == true)
        }
    }

    func testCompilerRejectsDuplicateIdsEmptyNodesAndInvalidJson() throws {
        let compiler = try compiler()
        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"},{"id":"a","type":"Echo"}]}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("Duplicate node id") == true)
        }
        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":"a","nodes":[]}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("no nodes") == true)
        }
        XCTAssertThrowsError(try compiler.compile("{")) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("invalid") == true)
        }
        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":null}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("edges") == true)
        }
    }

    func testCompilerMatchesKotlinJsonCoercion() async throws {
        let compiler = try compiler()

        let fractionalSteps = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"max_steps":4.0}"#
        )
        XCTAssertEqual(fractionalSteps.limits.maxSteps, 1000)

        let fractionalTimeout = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"timeout_ms":75.0}"#
        )
        XCTAssertEqual(fractionalTimeout.limits.timeout, .seconds(30))

        let halfTimeout = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"timeout_ms":75.5}"#
        )
        XCTAssertEqual(halfTimeout.limits.timeout, .seconds(30))

        let stringTimeout = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"timeout_ms":"75"}"#
        )
        XCTAssertEqual(stringTimeout.limits.timeout, .milliseconds(75))

        let stringSteps = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"max_steps":"4"}"#
        )
        XCTAssertEqual(stringSteps.limits.maxSteps, 4)

        let numericStart = try compiler.compile(
            #"{"start_node_id":1,"nodes":[{"id":"1","type":"Echo"}]}"#
        )
        XCTAssertEqual(numericStart.startNodeId, "1")

        let numericTarget = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"},{"id":"1","type":"Echo"}],"edges":[{"source":"a","action":"SUCCESS","target":1}]}"#
        )
        let shared = SharedStore(["value": 1])
        let last = try await numericTarget.flow.run(shared)
        XCTAssertEqual(last, "SUCCESS")
        XCTAssertEqual(shared.int("echo"), 1)

        let scientificTimeout = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"timeout_ms":1e2}"#
        )
        XCTAssertEqual(scientificTimeout.limits.timeout, .milliseconds(100))

        let scientificSteps = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"max_steps":1e1}"#
        )
        XCTAssertEqual(scientificSteps.limits.maxSteps, 10)

        let stringScientificTimeout = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"timeout_ms":"1e2"}"#
        )
        XCTAssertEqual(stringScientificTimeout.limits.timeout, .milliseconds(100))

        let decimalStart = try compiler.compile(
            #"{"start_node_id":1.0,"nodes":[{"id":"1.0","type":"Echo"}]}"#
        )
        XCTAssertEqual(decimalStart.startNodeId, "1.0")

        XCTAssertThrowsError(
            try compiler.compile(#"{"start_node_id":1.0,"nodes":[{"id":1,"type":"Echo"}]}"#)
        ) { error in
            XCTAssertTrue((error as? WorkflowCompileError)?.message.contains("1.0") == true)
        }

        let overflowSteps = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"max_steps":2147483648}"#
        )
        XCTAssertEqual(overflowSteps.limits.maxSteps, 1000)
    }

    func testNodeSpecHelpersMatchKotlinPrimitiveAccess() throws {
        let registry = NodeRegistry()
        try registry.register("Capture") { spec in
            try FieldCaptureNode(spec: spec)
        }
        let compiler = WorkflowCompiler(registry: registry)

        let fractional = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Capture","n":1.0}]}"#
        )
        let fractionalNode = fractional.nodes["a"] as? FieldCaptureNode
        XCTAssertNil(fractionalNode?.nInt)
        XCTAssertEqual(fractionalNode?.nText, "1.0")

        let numericString = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Capture","n":"1","max_retries":"3"}]}"#
        )
        let stringNode = numericString.nodes["a"] as? FieldCaptureNode
        XCTAssertEqual(stringNode?.nInt, 1)
        XCTAssertEqual(stringNode?.retries, 3)

        let numericModel = try compiler.compile(
            #"{"start_node_id":"a","nodes":[{"id":"a","type":"Capture","model":4}]}"#
        )
        XCTAssertEqual((numericModel.nodes["a"] as? FieldCaptureNode)?.model, "4")
    }

    func testBatchNodeExpandsSetPrep() async throws {
        let node = try SetBatchNode()
        let shared = SharedStore()
        try await node.run(shared)
        XCTAssertEqual(Set(shared["results"] as? [String] ?? []), Set(["a", "b", "c"]))
    }

    func testMaxStepsStopsCyclicFlow() async throws {
        let loop = try AgainNode()
        loop.on("again", loop)
        let flow = try Flow(start: loop, limits: RunLimits(timeout: .seconds(5), maxSteps: 8))
        do {
            _ = try await flow.run(SharedStore())
            XCTFail("expected max steps")
        } catch let error as MaxStepsExceededError {
            XCTAssertTrue(error.message.contains("maxSteps=8"))
        }
    }

    func testTimeoutStopsSlowFlow() async throws {
        let slow = try SlowLoopNode()
        slow.on("again", slow)
        let flow = try Flow(start: slow, limits: RunLimits(timeout: .milliseconds(50), maxSteps: 100))
        do {
            _ = try await flow.run(SharedStore())
            XCTFail("expected timeout")
        } catch is FlowTimeoutError {
        }
    }

    func testBatchFlowAndParallelBatchFlowProcessItems() async throws {
        let process = ProcessKeyNode(multiplier: 2, resultKey: "results")
        let batch = try MultiplyBatchFlow(start: process)
        let shared = SharedStore(["input": ["a": 1, "b": 2]])
        try await batch.run(shared)
        XCTAssertEqual(shared["results"] as? [String: Int], ["a": 2, "b": 4])

        let asyncProcess = ProcessKeyNode(multiplier: 3, resultKey: "asyncResults")
        let parallel = try MultiplyParallelBatchFlow(start: asyncProcess)
        try await parallel.run(shared)
        XCTAssertEqual(shared["asyncResults"] as? [String: Int], ["a": 3, "b": 6])
    }

    func testExamplesAndOnDeviceAgent() async throws {
        let hello = try await runHello()
        XCTAssertEqual(hello.string("message"), "hello from Flowmatic")

        let branching = try await runBranching(initialScore: 40)
        XCTAssertEqual(branching.string("result"), "pass")
        XCTAssertEqual(branching.int("attempts"), 2)
        XCTAssertEqual(branching.int("score"), 70)

        let total = try await runMapReduce(values: Array(0...99))
        XCTAssertEqual(total, (0...99).reduce(0, +))

        let fallback = try await runJsonWorkflow(forceFail: true)
        XCTAssertEqual(fallback.string("answer"), "local:ping")
        let cloud = try await runJsonWorkflow(forceFail: false)
        XCTAssertEqual(cloud.string("answer"), "cloud:gpt-4o:ping")

        let onDevice = try await runOnDeviceAgent(prompt: "hello")
        XCTAssertEqual(onDevice.string("answer"), "on-device:hello")
        XCTAssertEqual(onDevice.string("status"), "done")
    }
}

private final class FieldCaptureNode: Node, @unchecked Sendable {
    let nInt: Int?
    let nText: String?
    let retries: Int?
    let model: String?

    init(spec: NodeSpec) throws {
        self.nInt = spec.int("n")
        self.nText = spec.string("n")
        self.retries = spec.int("max_retries")
        self.model = spec.string("model")
        try super.init()
    }
}

private final class SetBatchNode: BatchNode, @unchecked Sendable {
    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        Set(["a", "b", "c"])
    }

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        prepRes as? String
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        let results = execRes as? BatchResults
        shared["results"] = results?.compactMap { $0 as? String } ?? []
        return nil
    }
}

private final class AgainNode: Node, @unchecked Sendable {

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        "again"
    }
}

private final class SlowLoopNode: Node, @unchecked Sendable {

    override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        try await Task.sleep(for: .milliseconds(200))
        return "ok"
    }

    override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        "again"
    }
}

private final class ProcessKeyNode: Node, @unchecked Sendable {
    let multiplier: Int
    let resultKey: String

    init(multiplier: Int, resultKey: String) {
        self.multiplier = multiplier
        self.resultKey = resultKey
        try! super.init()
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let key = params["key"] as! String
        let input = shared["input"] as! [String: Int]
        shared.withLock { values in
            var results = values[resultKey] as? [String: Int] ?? [:]
            results[key] = input[key]! * multiplier
            values[resultKey] = results
        }
        return nil
    }
}

private final class MultiplyBatchFlow: BatchFlow, @unchecked Sendable {
    override init(start: Node?, limits: RunLimits = .default) throws {
        try super.init(start: start, limits: limits)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let input = shared["input"] as! [String: Int]
        return BatchList(input.keys.map { Params(["key": $0]) })
    }
}

private final class MultiplyParallelBatchFlow: ParallelBatchFlow, @unchecked Sendable {
    override init(start: Node?, limits: RunLimits = .default) throws {
        try super.init(start: start, limits: limits)
    }

    override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let input = shared["input"] as! [String: Int]
        return BatchList(input.keys.map { Params(["key": $0]) })
    }
}
