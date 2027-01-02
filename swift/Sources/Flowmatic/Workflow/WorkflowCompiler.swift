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
        let decoded = try parseCompilerJSON(data)
        guard case .object(let definition) = decoded else {
            throw WorkflowCompileError("Workflow JSON is invalid: expected an object")
        }
        return try compile(definition)
    }

    private func compile(_ definition: [String: CompilerJSON]) throws -> CompiledWorkflow {
        guard let startNodeId = primitiveContent(definition["start_node_id"]), !startNodeId.isEmpty else {
            throw WorkflowCompileError("Workflow is missing start_node_id")
        }
        guard let nodesValue = definition["nodes"] else {
            throw WorkflowCompileError("Workflow is missing nodes")
        }
        guard case .array(let nodeSpecs) = nodesValue else {
            throw WorkflowCompileError("Workflow JSON is invalid: nodes must be an array")
        }
        if nodeSpecs.isEmpty {
            throw WorkflowCompileError("Workflow has no nodes")
        }

        var nodes: [String: Node] = [:]
        for element in nodeSpecs {
            guard case .object(let spec) = element else {
                throw WorkflowCompileError("Workflow JSON is invalid: each node must be an object")
            }
            guard let id = primitiveContent(spec["id"]), !id.isEmpty else {
                throw WorkflowCompileError("A node is missing id")
            }
            guard let type = primitiveContent(spec["type"]), !type.isEmpty else {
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
            var fields = spec
            fields.removeValue(forKey: "id")
            fields.removeValue(forKey: "type")
            var primitiveContent: [String: String] = [:]
            for (key, value) in fields {
                if let text = primitiveContentText(value) {
                    primitiveContent[key] = text
                }
            }
            nodes[id] = try registry.create(
                type,
                spec: NodeSpec(
                    id: id,
                    type: type,
                    fields: fields.mapValues { $0.toJSONValue() },
                    primitiveContent: primitiveContent
                )
            )
        }

        guard let start = nodes[startNodeId] else {
            throw WorkflowCompileError("start_node_id '\(startNodeId)' does not match any node")
        }

        let edges = try edgeList(definition["edges"])
        for element in edges {
            guard case .object(let edge) = element else {
                throw WorkflowCompileError("Workflow JSON is invalid: each edge must be an object")
            }
            guard let source = primitiveContent(edge["source"]), !source.isEmpty else {
                throw WorkflowCompileError("An edge is missing source")
            }
            let action = primitiveContent(edge["action"]) ?? "default"
            guard let sourceNode = nodes[source] else {
                throw WorkflowCompileError("Edge source '\(source)' does not match any node")
            }
            let targetValue = edge["target"]
            if targetValue == nil || targetValue == .null {
                continue
            }
            guard let target = primitiveContent(targetValue) else {
                throw WorkflowCompileError("Edge from '\(source)' has an invalid target")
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

    private func edgeList(_ value: CompilerJSON?) throws -> [CompilerJSON] {
        guard let value else { return [] }
        if case .null = value {
            throw WorkflowCompileError("Workflow JSON is invalid: edges must be an array")
        }
        guard case .array(let edges) = value else {
            throw WorkflowCompileError("Workflow JSON is invalid: edges must be an array")
        }
        return edges
    }

    private func readLimits(_ definition: [String: CompilerJSON]) throws -> RunLimits {
        let defaults = RunLimits.default
        let timeout: Duration
        if let timeoutMs = kotlinLong(definition["timeout_ms"]) {
            timeout = .milliseconds(timeoutMs)
        } else {
            timeout = defaults.timeout
        }
        let maxSteps = kotlinInt(definition["max_steps"]) ?? defaults.maxSteps
        return try RunLimits(timeout: timeout, maxSteps: maxSteps)
    }
}

private func primitiveContentText(_ value: CompilerJSON) -> String? {
    primitiveContent(value)
}

private func primitiveContent(_ value: CompilerJSON?) -> String? {
    guard let value else { return nil }
    switch value {
    case .null:
        return nil
    case .string(let text):
        return text
    case .number(let literal):
        return literal
    case .bool(let flag):
        return flag ? "true" : "false"
    case .array, .object:
        return nil
    }
}

private func kotlinLong(_ value: CompilerJSON?) -> Int64? {
    guard let value else { return nil }
    switch value {
    case .number(let literal), .string(let literal):
        return parseKotlinLongLiteral(literal)
    case .null, .bool, .array, .object:
        return nil
    }
}

private func kotlinInt(_ value: CompilerJSON?) -> Int? {
    guard let value else { return nil }
    switch value {
    case .number(let literal), .string(let literal):
        return parseKotlinIntLiteral(literal)
    case .null, .bool, .array, .object:
        return nil
    }
}
