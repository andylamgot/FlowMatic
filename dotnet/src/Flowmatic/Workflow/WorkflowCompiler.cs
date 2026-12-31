using System.Text.Json;

namespace Flowmatic.Workflow;

public sealed class CompiledWorkflow
{
    public CompiledWorkflow(
        AsyncFlow flow,
        IReadOnlyDictionary<string, BaseNode> nodes,
        string startNodeId,
        RunLimits limits)
    {
        Flow = flow;
        Nodes = nodes;
        StartNodeId = startNodeId;
        Limits = limits;
    }

    public AsyncFlow Flow { get; }

    public IReadOnlyDictionary<string, BaseNode> Nodes { get; }

    public string StartNodeId { get; }

    public RunLimits Limits { get; }
}

public sealed class WorkflowCompiler
{
    private readonly NodeRegistry _registry;
    private readonly JsonDocumentOptions _documentOptions;

    public WorkflowCompiler(NodeRegistry registry)
    {
        _registry = registry;
        _documentOptions = new JsonDocumentOptions
        {
            AllowTrailingCommas = false,
            CommentHandling = JsonCommentHandling.Disallow,
        };
    }

    public CompiledWorkflow Compile(string definition)
    {
        JsonDocument document;
        try
        {
            document = JsonDocument.Parse(definition, _documentOptions);
        }
        catch (Exception exc)
        {
            throw new WorkflowCompileException($"Workflow JSON is invalid: {exc.Message}");
        }

        using (document)
        {
            return Compile(document.RootElement);
        }
    }

    public CompiledWorkflow Compile(JsonElement definition)
    {
        if (definition.ValueKind != JsonValueKind.Object)
        {
            throw new WorkflowCompileException("Workflow JSON is invalid: root must be an object");
        }

        var startNodeId = StringOrNull(definition, "start_node_id")
            ?? throw new WorkflowCompileException("Workflow is missing start_node_id");

        if (!definition.TryGetProperty("nodes", out var nodeSpecs) || nodeSpecs.ValueKind != JsonValueKind.Array)
        {
            throw new WorkflowCompileException("Workflow is missing nodes");
        }

        if (nodeSpecs.GetArrayLength() == 0)
        {
            throw new WorkflowCompileException("Workflow has no nodes");
        }

        var nodes = new Dictionary<string, BaseNode>();
        foreach (var spec in nodeSpecs.EnumerateArray())
        {
            if (spec.ValueKind != JsonValueKind.Object)
            {
                throw new WorkflowCompileException("A node is missing id");
            }

            var id = StringOrNull(spec, "id")
                ?? throw new WorkflowCompileException("A node is missing id");
            var type = StringOrNull(spec, "type")
                ?? throw new WorkflowCompileException($"Node '{id}' is missing type");
            if (nodes.ContainsKey(id))
            {
                throw new WorkflowCompileException($"Duplicate node id '{id}'");
            }

            if (!_registry.Contains(type))
            {
                var registered = string.Join(", ", _registry.Types().OrderBy(t => t, StringComparer.Ordinal));
                throw new WorkflowCompileException(
                    $"Unknown node type '{type}' for node '{id}'. Registered types: {registered}");
            }

            nodes[id] = _registry.Create(type, spec.Clone());
        }

        if (!nodes.ContainsKey(startNodeId))
        {
            throw new WorkflowCompileException($"start_node_id '{startNodeId}' does not match any node");
        }

        if (definition.TryGetProperty("edges", out var edges))
        {
            if (edges.ValueKind != JsonValueKind.Array)
            {
                throw new WorkflowCompileException("Workflow edges must be an array");
            }

            foreach (var edge in edges.EnumerateArray())
            {
                if (edge.ValueKind != JsonValueKind.Object)
                {
                    throw new WorkflowCompileException("An edge is missing source");
                }

                var source = StringOrNull(edge, "source")
                    ?? throw new WorkflowCompileException("An edge is missing source");
                var action = StringOrNull(edge, "action") ?? "default";
                if (!nodes.TryGetValue(source, out var sourceNode))
                {
                    throw new WorkflowCompileException($"Edge source '{source}' does not match any node");
                }

                if (!edge.TryGetProperty("target", out var targetElement) ||
                    targetElement.ValueKind is JsonValueKind.Null or JsonValueKind.Undefined)
                {
                    continue;
                }

                var target = PrimitiveContent(targetElement)
                    ?? throw new WorkflowCompileException($"Edge from '{source}' has an invalid target");
                if (!nodes.TryGetValue(target, out var targetNode))
                {
                    throw new WorkflowCompileException(
                        $"Dangling edge: '{source}' --{action}--> '{target}' but '{target}' is not a node");
                }

                sourceNode.Next(targetNode, action);
            }
        }

        var limits = ReadLimits(definition);
        var flow = new AsyncFlow(nodes[startNodeId], limits);
        return new CompiledWorkflow(flow, nodes, startNodeId, limits);
    }

    public Flow CompileSync(string definition)
    {
        var compiled = Compile(definition);
        var flow = new Flow(compiled.Nodes[compiled.StartNodeId], compiled.Limits);
        flow.Start(compiled.Nodes[compiled.StartNodeId]);
        return flow;
    }

    private static string? StringOrNull(JsonElement obj, string key)
    {
        if (!obj.TryGetProperty(key, out var value) || value.ValueKind is JsonValueKind.Null or JsonValueKind.Undefined)
        {
            return null;
        }

        return PrimitiveContent(value);
    }

    private static string? PrimitiveContent(JsonElement value) => value.ValueKind switch
    {
        JsonValueKind.String => value.GetString(),
        JsonValueKind.Number or JsonValueKind.True or JsonValueKind.False => value.GetRawText(),
        _ => null,
    };

    private static RunLimits ReadLimits(JsonElement definition)
    {
        var defaults = RunLimits.Default;
        var timeout = defaults.Timeout;
        var maxSteps = defaults.MaxSteps;

        if (definition.TryGetProperty("timeout_ms", out var timeoutElement) &&
            JsonValues.TryGetIntegralNumber(timeoutElement, out var timeoutMs))
        {
            timeout = TimeSpan.FromMilliseconds(timeoutMs);
        }

        if (definition.TryGetProperty("max_steps", out var maxStepsElement) &&
            JsonValues.TryGetIntegralNumber(maxStepsElement, out var parsedSteps) &&
            parsedSteps >= int.MinValue &&
            parsedSteps <= int.MaxValue)
        {
            maxSteps = (int)parsedSteps;
        }

        return new RunLimits(timeout, maxSteps);
    }
}
