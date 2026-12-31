using Flowmatic.Runtime;

namespace Flowmatic;

public class Flow : BaseNode
{
    public Flow(BaseNode? start = null, RunLimits? limits = null)
    {
        StartNode = start;
        Limits = limits ?? RunLimits.Default;
    }

    public BaseNode? StartNode { get; private set; }

    public RunLimits Limits { get; set; }

    public BaseNode Start(BaseNode start)
    {
        StartNode = start;
        return start;
    }

    public BaseNode? GetNextNode(BaseNode current, string? action)
    {
        var key = action ?? "default";
        return SuccessorsOf(current, key);
    }

    internal virtual string? Orchestrate(
        Dictionary<string, object?> shared,
        IReadOnlyDictionary<string, object?>? parameters = null)
    {
        var start = StartNode ?? throw new FlowConfigurationException("Flow has no start node");
        var merged = parameters ?? Params;
        BaseNode? current = start;
        string? lastAction = null;
        var run = Runtime.Runtime.CurrentRun();
        while (current is not null)
        {
            run.RecordStep();
            current.SetParams(merged);
            lastAction = current.RunInternal(shared);
            current = GetNextNode(current, lastAction);
        }

        return lastAction;
    }

    internal override string? RunInternal(Dictionary<string, object?> shared)
    {
        var prepRes = Prep(shared);
        var orchRes = Orchestrate(shared);
        return Post(shared, prepRes, orchRes);
    }

    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) =>
        execRes as string;

    public override string? Run(Dictionary<string, object?> shared) => Run(shared, Limits);

    public string? Run(Dictionary<string, object?> shared, RunLimits limits)
    {
        var existing = Runtime.Runtime.CurrentRunOrNull();
        if (existing is not null)
        {
            return RunInternal(shared);
        }

        var context = new RunContext(limits);
        return Runtime.Runtime.WithRun(context, () =>
        {
            SeedRunParams();
            return RunInternal(shared);
        });
    }

    private static BaseNode? SuccessorsOf(BaseNode current, string key) =>
        current.Successors.TryGetValue(key, out var next) ? next : null;
}
