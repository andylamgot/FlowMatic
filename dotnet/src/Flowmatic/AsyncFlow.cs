using Flowmatic.Runtime;

namespace Flowmatic;

public class AsyncFlow : Flow
{
    public AsyncFlow(BaseNode? start = null, RunLimits? limits = null)
        : base(start, limits)
    {
    }

    public virtual Task<object?> PrepAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken = default) =>
        Task.FromResult(Prep(shared));

    public virtual Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default) =>
        Task.FromResult(Post(shared, prepRes, execRes));

    internal virtual async Task<string?> OrchestrateAsync(
        Dictionary<string, object?> shared,
        IReadOnlyDictionary<string, object?>? parameters,
        CancellationToken cancellationToken)
    {
        var start = StartNode ?? throw new FlowConfigurationException("Flow has no start node");
        var merged = parameters ?? Params;
        BaseNode? current = start;
        string? lastAction = null;
        var run = Runtime.Runtime.CurrentRun();
        while (current is not null)
        {
            cancellationToken.ThrowIfCancellationRequested();
            run.RecordStep();
            current.SetParams(merged);
            lastAction = await RunNodeAsync(current, shared, cancellationToken).ConfigureAwait(false);
            current = GetNextNode(current, lastAction);
        }

        return lastAction;
    }

    internal virtual async Task<string?> RunInternalAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken)
    {
        var prepRes = await PrepAsync(shared, cancellationToken).ConfigureAwait(false);
        var orchRes = await OrchestrateAsync(shared, null, cancellationToken).ConfigureAwait(false);
        return await PostAsync(shared, prepRes, orchRes, cancellationToken).ConfigureAwait(false);
    }

    public Task<string?> RunAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken = default) =>
        RunAsync(shared, Limits, cancellationToken);

    public async Task<string?> RunAsync(
        Dictionary<string, object?> shared,
        RunLimits limits,
        CancellationToken cancellationToken = default)
    {
        var existing = Runtime.Runtime.CurrentRunOrNull();
        if (existing is not null)
        {
            return await RunInternalAsync(shared, cancellationToken).ConfigureAwait(false);
        }

        var context = new RunContext(limits);
        using var timeoutCts = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        if (limits.Timeout < TimeSpan.MaxValue)
        {
            timeoutCts.CancelAfter(limits.Timeout);
        }

        try
        {
            return await Runtime.Runtime.WithRunAsync(context, async () =>
            {
                SeedRunParams();
                return await RunInternalAsync(shared, timeoutCts.Token).ConfigureAwait(false);
            }).ConfigureAwait(false);
        }
        catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested)
        {
            throw new FlowTimeoutException($"Flow exceeded timeout of {limits.Timeout}");
        }
    }

    internal override string? RunInternal(Dictionary<string, object?> shared)
    {
        throw new FlowConfigurationException("Use RunAsync for AsyncFlow");
    }

    public override string? Run(Dictionary<string, object?> shared)
    {
        throw new FlowConfigurationException("Use RunAsync for AsyncFlow");
    }

    internal static Task<string?> RunNodeAsync(
        BaseNode node,
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken) =>
        node switch
        {
            AsyncFlow asyncFlow => asyncFlow.RunInternalAsync(shared, cancellationToken),
            AsyncNode asyncNode => asyncNode.RunInternalAsync(shared, cancellationToken),
            _ => Task.FromResult(node.RunInternal(shared)),
        };
}

public class AsyncBatchFlow : AsyncFlow
{
    public AsyncBatchFlow(BaseNode? start = null, RunLimits? limits = null)
        : base(start, limits)
    {
    }

    internal override async Task<string?> RunInternalAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken)
    {
        var prepRes = await PrepAsync(shared, cancellationToken).ConfigureAwait(false);
        var batches = BatchHelpers.AsParamBatches(prepRes);
        foreach (var batchParams in batches)
        {
            var merged = ParamCopy.Copy(Params);
            foreach (var pair in batchParams)
            {
                merged[pair.Key] = pair.Value;
            }

            await OrchestrateAsync(shared, merged, cancellationToken).ConfigureAwait(false);
        }

        return await PostAsync(shared, prepRes, null, cancellationToken).ConfigureAwait(false);
    }
}

public class AsyncParallelBatchFlow : AsyncFlow
{
    public AsyncParallelBatchFlow(BaseNode? start = null, RunLimits? limits = null)
        : base(start, limits)
    {
    }

    internal override async Task<string?> RunInternalAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken)
    {
        var prepRes = await PrepAsync(shared, cancellationToken).ConfigureAwait(false);
        var batches = BatchHelpers.AsParamBatches(prepRes);
        await ParallelWork.WhenAllFailFastAsync(
            batches.Select(batchParams => new Func<CancellationToken, Task<string?>>(token =>
            {
                var merged = ParamCopy.Copy(Params);
                foreach (var pair in batchParams)
                {
                    merged[pair.Key] = pair.Value;
                }

                return OrchestrateAsync(shared, merged, token);
            })),
            cancellationToken).ConfigureAwait(false);
        cancellationToken.ThrowIfCancellationRequested();
        return await PostAsync(shared, prepRes, null, cancellationToken).ConfigureAwait(false);
    }
}
