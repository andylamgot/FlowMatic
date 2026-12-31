import Foundation

public struct CompiledWorkflow: Sendable {
    public let flow: Flow
    public let nodes: [String: Node]
    public let startNodeId: String
    public let limits: RunLimits
}

public struct WorkflowCompiler: Sendable {
    private let registry: NodeRegistry

    public init(registry: NodeRegistry) {
        self.registry = registry
    }

    public func compile(_ definition: String) throws -> CompiledWorkflow {
        guard let data = definition.data(using: .utf8) else {
            throw WorkflowCompileError("Workflow JSON is invalid: not UTF-8")
        }
        return try compile(data)
    }

    public func compile(_ data: Data) throws -> CompiledWorkflow {
        let decoded: RawWorkflow
        do {
            decoded = try JSONDecoder().decode(RawWorkflow.self, from: data)
        } catch {
            throw WorkflowCompileError("Workflow JSON is invalid: \(error.localizedDescription)")
        }
        return try compile(decoded)
    }

    private func compile(_ definition: RawWorkflow) throws -> CompiledWorkflow {
        guard let startNodeId = definition.startNodeId, !startNodeId.isEmpty else {
            throw WorkflowCompileError("Workflow is missing start_node_id")
        }
        guard let nodeSpecs = definition.nodes else {
            throw WorkflowCompileError("Workflow is missing nodes")
        }
        if nodeSpecs.isEmpty {
            throw WorkflowCompileError("Workflow has no nodes")
        }

        var nodes: [String: Node] = [:]
        for spec in nodeSpecs {
            guard let id = spec.id, !id.isEmpty else {
                throw WorkflowCompileError("A node is missing id")
            }
            guard let type = spec.type, !type.isEmpty else {
                throw WorkflowCompileError("Node '\(id)' is missing type")
            }
            if nodes[id] != nil {
                throw WorkflowCompileError("Duplicate node id '\(id)'")
            }
            if !registry.contains(type) {
                let registered = registry.types().sorted().joined(separator: ", ")
                throw WorkflowCompileError(
                    "Unknown node type '\(type)' for node '\(id)'. Registered types: [\(registered)]"
                )
            }
            nodes[id] = try registry.create(type, spec: spec.asNodeSpec(id: id, type: type))
        }

        guard let start = nodes[startNodeId] else {
            throw WorkflowCompileError("start_node_id '\(startNodeId)' does not match any node")
        }

        for edge in definition.edges ?? [] {
            guard let source = edge.source, !source.isEmpty else {
                throw WorkflowCompileError("An edge is missing source")
            }
            let action = edge.action ?? "default"
            guard let sourceNode = nodes[source] else {
                throw WorkflowCompileError("Edge source '\(source)' does not match any node")
            }
            guard let target = edge.target else {
                continue
            }
            guard let targetNode = nodes[target] else {
                throw WorkflowCompileError(
                    "Dangling edge: '\(source)' --\(action)--> '\(target)' but '\(target)' is not a node"
                )
            }
            sourceNode.next(targetNode, action: action)
        }

        let limits = try readLimits(definition)
        let flow = try Flow(start: start, limits: limits)
        return CompiledWorkflow(
            flow: flow,
            nodes: nodes,
            startNodeId: startNodeId,
            limits: limits
        )
    }

    private func readLimits(_ definition: RawWorkflow) throws -> RunLimits {
        let defaults = RunLimits.default
        let timeout: Duration
        if let timeoutMs = definition.timeoutMs {
            timeout = .milliseconds(timeoutMs)
        } else {
            timeout = defaults.timeout
        }
        return try RunLimits(
            timeout: timeout,
            maxSteps: definition.maxSteps ?? defaults.maxSteps
        )
    }
}

private struct RawWorkflow: Decodable {
    var startNodeId: String?
    var nodes: [RawNode]?
    var edges: [RawEdge]?
    var timeoutMs: Int?
    var maxSteps: Int?

    enum CodingKeys: String, CodingKey {
        case startNodeId = "start_node_id"
        case nodes
        case edges
        case timeoutMs = "timeout_ms"
        case maxSteps = "max_steps"
    }
}

private struct RawNode: Decodable {
    var id: String?
    var type: String?
    var fields: [String: JSONValue]

    init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: DynamicKey.self)
        id = try container.decodeIfPresent(String.self, forKey: DynamicKey("id"))
        type = try container.decodeIfPresent(String.self, forKey: DynamicKey("type"))
        var fields: [String: JSONValue] = [:]
        for key in container.allKeys where key.stringValue != "id" && key.stringValue != "type" {
            fields[key.stringValue] = try container.decode(JSONValue.self, forKey: key)
        }
        self.fields = fields
    }

    func asNodeSpec(id: String, type: String) -> NodeSpec {
        NodeSpec(id: id, type: type, fields: fields)
    }
}

private struct RawEdge: Decodable {
    var source: String?
    var action: String?
    var target: String?
}
