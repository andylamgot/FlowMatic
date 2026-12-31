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
        let decoded: JSONValue
        do {
            decoded = try JSONDecoder().decode(JSONValue.self, from: data)
        } catch {
            throw WorkflowCompileError("Workflow JSON is invalid: \(error.localizedDescription)")
        }
        guard case .object(let definition) = decoded else {
            throw WorkflowCompileError("Workflow JSON is invalid: expected an object")
        }
        return try compile(definition, raw: data)
    }

    private func compile(_ definition: [String: JSONValue], raw: Data) throws -> CompiledWorkflow {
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
            nodes[id] = try registry.create(type, spec: NodeSpec(id: id, type: type, fields: fields))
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

        let limits = try readLimits(definition, raw: raw)
        let flow = try Flow(start: start, limits: limits)
        return CompiledWorkflow(
            flow: flow,
            nodes: nodes,
            startNodeId: startNodeId,
            limits: limits
        )
    }

    private func edgeList(_ value: JSONValue?) throws -> [JSONValue] {
        guard let value else { return [] }
        if case .null = value {
            throw WorkflowCompileError("Workflow JSON is invalid: edges must be an array")
        }
        guard case .array(let edges) = value else {
            throw WorkflowCompileError("Workflow JSON is invalid: edges must be an array")
        }
        return edges
    }

    private func readLimits(_ definition: [String: JSONValue], raw: Data) throws -> RunLimits {
        let defaults = RunLimits.default
        let rawObject = (try? JSONSerialization.jsonObject(with: raw)) as? [String: Any]
        let timeout: Duration
        if isFractionalJSONNumber(rawObject?["timeout_ms"]) {
            timeout = defaults.timeout
        } else if let timeoutMs = integerValue(definition["timeout_ms"]) {
            timeout = .milliseconds(timeoutMs)
        } else {
            timeout = defaults.timeout
        }
        let maxSteps: Int
        if isFractionalJSONNumber(rawObject?["max_steps"]) {
            maxSteps = defaults.maxSteps
        } else {
            maxSteps = integerValue(definition["max_steps"]) ?? defaults.maxSteps
        }
        return try RunLimits(timeout: timeout, maxSteps: maxSteps)
    }
}

private func isFractionalJSONNumber(_ value: Any?) -> Bool {
    guard let number = value as? NSNumber else { return false }
    let type = String(cString: number.objCType)
    return type == "d" || type == "f"
}

private func primitiveContent(_ value: JSONValue?) -> String? {
    guard let value else { return nil }
    switch value {
    case .null:
        return nil
    case .string(let text):
        return text
    case .int(let number):
        return String(number)
    case .double(let number):
        if number.rounded() == number, let whole = Int(exactly: number) {
            return String(whole)
        }
        return String(number)
    case .bool(let flag):
        return flag ? "true" : "false"
    case .array, .object:
        return nil
    }
}

private func integerValue(_ value: JSONValue?) -> Int? {
    guard let value else { return nil }
    switch value {
    case .int(let number):
        return number
    case .string(let text):
        return Int(text)
    case .double, .bool, .null, .array, .object:
        return nil
    }
}
