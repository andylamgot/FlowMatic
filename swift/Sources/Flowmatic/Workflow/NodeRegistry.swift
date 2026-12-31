import Synchronization

public struct NodeSpec: Sendable {
    public let id: String
    public let type: String
    public let fields: [String: JSONValue]

    public init(id: String, type: String, fields: [String: JSONValue] = [:]) {
        self.id = id
        self.type = type
        self.fields = fields
    }

    public func string(_ key: String) -> String? {
        fields[key]?.stringValue
    }

    public func int(_ key: String) -> Int? {
        fields[key]?.intValue
    }
}

public typealias NodeFactory = @Sendable (NodeSpec) throws -> Node

public final class NodeRegistry: Sendable {
    private let factories: MutexFactories

    public init() {
        self.factories = MutexFactories()
    }

    @discardableResult
    public func register(_ type: String, factory: @escaping NodeFactory) throws -> NodeRegistry {
        guard !type.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else {
            throw FlowConfigurationError("node type must not be blank")
        }
        factories.set(type, factory)
        return self
    }

    public func contains(_ type: String) -> Bool {
        factories.contains(type)
    }

    public func types() -> Set<String> {
        factories.types()
    }

    public func create(_ type: String, spec: NodeSpec) throws -> Node {
        guard let factory = factories.get(type) else {
            let registered = factories.types().sorted().joined(separator: ", ")
            throw WorkflowCompileError("Unknown node type '\(type)'. Registered types: [\(registered)]")
        }
        return try factory(spec)
    }
}

final class MutexFactories: Sendable {
    private let storage = Mutex<[String: NodeFactory]>([:])

    func set(_ type: String, _ factory: @escaping NodeFactory) {
        storage.withLock { $0[type] = factory }
    }

    func contains(_ type: String) -> Bool {
        storage.withLock { $0[type] != nil }
    }

    func types() -> Set<String> {
        storage.withLock { Set($0.keys) }
    }

    func get(_ type: String) -> NodeFactory? {
        storage.withLock { $0[type] }
    }
}
