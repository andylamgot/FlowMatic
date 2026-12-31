using Flowmatic.Runtime;

namespace Flowmatic;

public abstract class BaseNode
{
    internal readonly Dictionary<string, BaseNode> Successors = new();

    internal Dictionary<string, object?> LocalParams = new();

    public Dictionary<string, object?> Params =>
        Runtime.Runtime.CurrentRunOrNull()?.ParamsOf(this) ?? LocalParams;

    internal void SeedRunParams()
    {
        Runtime.Runtime.CurrentRun().SetParams(this, LocalParams);
    }

    public virtual void SetParams(IReadOnlyDictionary<string, object?>? parameters)
    {
        var copied = ParamCopy.Copy(parameters);
        var run = Runtime.Runtime.CurrentRunOrNull();
        if (run is not null)
        {
            run.SetParams(this, copied);
        }
        else
        {
            LocalParams = copied;
        }
    }

    public BaseNode Next(BaseNode node, string action = "default")
    {
        Successors[action] = node;
        return node;
    }

    public BaseNode Then(BaseNode node) => Next(node);

    public ConditionalTransition On(string action) => new(this, action);

    public static ConditionalTransition operator -(BaseNode src, string action) => src.On(action);

    public virtual object? Prep(Dictionary<string, object?> shared) => null;

    public virtual object? Exec(object? prepRes) => null;

    public virtual string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) => null;

    internal virtual object? ExecInternal(object? prepRes) => Exec(prepRes);

    internal virtual string? RunInternal(Dictionary<string, object?> shared)
    {
        var prepRes = Prep(shared);
        var execRes = ExecInternal(prepRes);
        return Post(shared, prepRes, execRes);
    }

    public virtual string? Run(Dictionary<string, object?> shared) => RunInternal(shared);
}

public sealed class ConditionalTransition
{
    private readonly BaseNode _src;
    private readonly string _action;

    internal ConditionalTransition(BaseNode src, string action)
    {
        _src = src;
        _action = action;
    }

    public BaseNode Then(BaseNode target) => _src.Next(target, _action);
}
