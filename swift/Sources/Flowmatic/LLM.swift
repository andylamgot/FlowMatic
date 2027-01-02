public protocol LLMClient: Sendable {
    func complete(prompt: String) async throws -> String
}

public struct LocalLLMClient: LLMClient {
    public var prefix: String

    public init(prefix: String = "local") {
        self.prefix = prefix
    }

    public func complete(prompt: String) async throws -> String {
        "\(prefix):\(prompt)"
    }
}

open class LLMNode: Node, @unchecked Sendable {
    public let client: any LLMClient
    public let promptKey: String
    public let answerKey: String

    public init(
        client: any LLMClient,
        promptKey: String = "prompt",
        answerKey: String = "answer",
        maxRetries: Int = 1,
        wait: Duration = .zero
    ) throws {
        self.client = client
        self.promptKey = promptKey
        self.answerKey = answerKey
        try super.init(maxRetries: maxRetries, wait: wait)
    }

    open override func prep(_ shared: SharedStore) async throws -> (any Sendable)? {
        shared.string(promptKey) ?? ""
    }

    open override func exec(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let prompt = prepRes as? String ?? ""
        return try await client.complete(prompt: prompt)
    }

    open override func post(
        _ shared: SharedStore,
        prepRes: (any Sendable)?,
        execRes: (any Sendable)?
    ) async throws -> String? {
        shared[answerKey] = execRes as? String
        return "SUCCESS"
    }
}
