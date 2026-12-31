import Flowmatic

public final class HelloNode: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["message"] = "hello from Flowmatic"
        return shared["message"]
    }
}

public func runHello() async throws -> SharedStore {
    let shared = SharedStore()
    try await Flow(start: HelloNode()).run(shared)
    return shared
}

public final class ScoreNode: Node, @unchecked Sendable {

    public override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        let score = shared.int("score") ?? 0
        return score >= 70 ? "pass" : "retry"
    }
}

public final class PassNode: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["result"] = "pass"
        return nil
    }
}

public final class RetryScoreNode: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["score"] = (shared.int("score") ?? 0) + 15
        shared["attempts"] = (shared.int("attempts") ?? 0) + 1
        return nil
    }
}

public func runBranching(initialScore: Int) async throws -> SharedStore {
    let score = try ScoreNode()
    let pass = try PassNode()
    let retry = try RetryScoreNode()
    score.on("pass", pass)
    score.on("retry", retry)
    retry.then(score)
    let shared = SharedStore(["score": initialScore, "attempts": 0])
    try await Flow(start: score).run(shared)
    return shared
}

public final class ChunkSumNode: BatchNode, @unchecked Sendable {
    private let chunkSize: Int

    public init(chunkSize: Int = 10) throws {
        self.chunkSize = chunkSize
        try super.init()
    }

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let values = shared["values"] as? [Int] ?? []
        var chunks: [[Int]] = []
        var index = 0
        while index < values.count {
            let end = min(index + chunkSize, values.count)
            chunks.append(Array(values[index..<end]))
            index = end
        }
        return BatchList(chunks)
    }

    public override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let chunk = prepRes as? [Int] ?? []
        return chunk.reduce(0, +)
    }

    public override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        let raw = execRes as? [any Sendable] ?? []
        shared["chunkSums"] = raw.compactMap { $0 as? Int }
        return "default"
    }
}

public final class ReduceSumNode: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        let chunks = shared["chunkSums"] as? [Int] ?? []
        shared["total"] = chunks.reduce(0, +)
        return nil
    }
}

public func runMapReduce(values: [Int]) async throws -> Int {
    let chunk = try ChunkSumNode()
    let reduce = try ReduceSumNode()
    chunk.then(reduce)
    let shared = SharedStore(["values": values])
    try await Flow(start: chunk).run(shared)
    return shared.int("total") ?? 0
}

public let sampleWorkflow = """
{"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
"""

public final class ExampleCloudLLM: Node, @unchecked Sendable {
    public let model: String

    public init(model: String) throws {
        self.model = model
        try super.init()
    }

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared
    }

    public override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let shared = prepRes as! SharedStore
        if shared.bool("force_fail") == true {
            return "FAIL"
        }
        let prompt = shared.string("prompt") ?? ""
        shared["answer"] = "cloud:\(model):\(prompt)"
        return "SUCCESS"
    }

    public override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        execRes as? String
    }
}

public final class ExampleLocalLLM: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared
    }

    public override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let shared = prepRes as! SharedStore
        let prompt = shared.string("prompt") ?? ""
        shared["answer"] = "local:\(prompt)"
        return "SUCCESS"
    }

    public override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        execRes as? String
    }
}

public func exampleRegistry() throws -> NodeRegistry {
    let registry = NodeRegistry()
    try registry.register("CloudLLM") { spec in
        try ExampleCloudLLM(model: spec.string("model") ?? "gpt-4o")
    }
    try registry.register("LocalLLM") { _ in
        try ExampleLocalLLM()
    }
    return registry
}

public func runJsonWorkflow(forceFail: Bool) async throws -> SharedStore {
    let compiled = try WorkflowCompiler(registry: exampleRegistry()).compile(sampleWorkflow)
    let shared = SharedStore(["prompt": "ping", "force_fail": forceFail])
    try await compiled.flow.run(shared)
    return shared
}

public struct OnDeviceLLMClient: LLMClient {
    public init() {}

    public func complete(prompt: String) async throws -> String {
        "on-device:\(prompt)"
    }
}

public final class DecideNode: Node, @unchecked Sendable {

    public override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        if shared.string("answer") != nil {
            return "done"
        }
        return "ask"
    }
}

public final class DoneNode: Node, @unchecked Sendable {

    public override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared["status"] = "done"
        return nil
    }
}

public func runOnDeviceAgent(prompt: String) async throws -> SharedStore {
    let decide = try DecideNode()
    let llm = try LLMNode(client: OnDeviceLLMClient())
    let done = try DoneNode()
    decide.on("ask", llm)
    decide.on("done", done)
    llm.on("SUCCESS", decide)
    let shared = SharedStore(["prompt": prompt])
    try await Flow(start: decide).run(shared)
    return shared
}
