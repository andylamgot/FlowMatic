using System.Text.Json;

namespace Flowmatic.Workflow;

public delegate BaseNode NodeFactory(JsonElement spec);

public sealed class NodeRegistry
{
    private readonly Dictionary<string, NodeFactory> _factories = new();

    public NodeRegistry Register(string type, NodeFactory factory)
    {
        if (string.IsNullOrWhiteSpace(type))
        {
            throw new ArgumentException("node type must not be blank", nameof(type));
        }

        _factories[type] = factory;
        return this;
    }

    public bool Contains(string type) => _factories.ContainsKey(type);

    public IReadOnlyCollection<string> Types() => _factories.Keys.ToArray();

    public BaseNode Create(string type, JsonElement spec)
    {
        if (!_factories.TryGetValue(type, out var factory))
        {
            throw new WorkflowCompileException(
                $"Unknown node type '{type}'. Registered types: {string.Join(", ", _factories.Keys.OrderBy(k => k, StringComparer.Ordinal))}");
        }

        return factory(spec);
    }
}
