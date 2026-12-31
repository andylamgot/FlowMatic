namespace Flowmatic.Runtime;

internal sealed class RetrySlot
{
    public int Value;
}

internal sealed class RunContext
{
    private readonly Dictionary<BaseNode, Dictionary<string, object?>> _paramsByNode = new();
    private readonly long _startedAtMs;

    public RunContext(RunLimits limits)
    {
        Limits = limits;
        _startedAtMs = NowMs();
    }

    public RunLimits Limits { get; }

    public int Steps { get; private set; }

    public Dictionary<string, object?> ParamsOf(BaseNode node)
    {
        if (!_paramsByNode.TryGetValue(node, out var existing))
        {
            existing = new Dictionary<string, object?>();
            _paramsByNode[node] = existing;
        }

        return existing;
    }

    public void SetParams(BaseNode node, IReadOnlyDictionary<string, object?>? parameters)
    {
        _paramsByNode[node] = ParamCopy.Copy(parameters);
    }

    public void RecordStep()
    {
        Steps += 1;
        if (Steps > Limits.MaxSteps)
        {
            throw new MaxStepsExceededException(
                $"Flow exceeded maxSteps={Limits.MaxSteps}; a cyclic or runaway graph was stopped");
        }

        var elapsed = NowMs() - _startedAtMs;
        if (elapsed > Limits.Timeout.TotalMilliseconds)
        {
            throw new FlowTimeoutException(
                $"Flow exceeded timeout of {Limits.Timeout} after {elapsed}ms");
        }
    }

    internal static long NowMs() => DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
}

internal static class Runtime
{
    private static readonly AsyncLocal<RunContext?> Run = new();
    private static readonly AsyncLocal<RetrySlot?> Retry = new();

    public static RunContext CurrentRun() =>
        Run.Value ?? throw new InvalidOperationException(
            "No Flowmatic run is active; params and CurRetry are only valid during Run()");

    public static RunContext? CurrentRunOrNull() => Run.Value;

    public static int CurrentRetry() => Retry.Value?.Value ?? 0;

    public static void SetRetry(int value)
    {
        var slot = Retry.Value;
        if (slot is not null)
        {
            slot.Value = value;
        }
        else
        {
            Retry.Value = new RetrySlot { Value = value };
        }
    }

    public static T WithRun<T>(RunContext context, Func<T> block)
    {
        var previousRun = Run.Value;
        var previousRetry = Retry.Value;
        Run.Value = context;
        Retry.Value = new RetrySlot();
        try
        {
            return block();
        }
        finally
        {
            Run.Value = previousRun;
            Retry.Value = previousRetry;
        }
    }

    public static async Task<T> WithRunAsync<T>(RunContext context, Func<Task<T>> block)
    {
        var previousRun = Run.Value;
        var previousRetry = Retry.Value;
        Run.Value = context;
        Retry.Value = new RetrySlot();
        try
        {
            return await block().ConfigureAwait(false);
        }
        finally
        {
            Run.Value = previousRun;
            Retry.Value = previousRetry;
        }
    }

    public static T WithFreshRetry<T>(Func<T> block)
    {
        var previous = Retry.Value;
        Retry.Value = new RetrySlot();
        try
        {
            return block();
        }
        finally
        {
            Retry.Value = previous;
        }
    }

    public static async Task<T> WithFreshRetryAsync<T>(Func<Task<T>> block)
    {
        var previous = Retry.Value;
        Retry.Value = new RetrySlot();
        try
        {
            return await block().ConfigureAwait(false);
        }
        finally
        {
            Retry.Value = previous;
        }
    }
}
