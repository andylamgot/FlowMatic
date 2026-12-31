using Flowmatic.Runtime;

namespace Flowmatic;

public class AsyncNode : Node
{
    public AsyncNode(int maxRetries = 1, TimeSpan? wait = null)
        : base(maxRetries, wait)
    {
    }

    public virtual Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult(Prep(shared));

    public virtual Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default) =>
        Task.FromResult(Exec(prepRes));

    public virtual Task<object?> ExecFallbackAsync(object? prepRes, Exception exc, CancellationToken cancellationToken = default) =>
        Task.FromResult(ExecFallback(prepRes, exc));

    public virtual Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default) =>
        Task.FromResult(Post(shared, prepRes, execRes));

    internal virtual async Task<object?> ExecInternalAsync(object? prepRes, CancellationToken cancellationToken)
    {
        Exception? lastError = null;
        for (var attempt = 0; attempt < MaxRetries; attempt++)
        {
            Runtime.Runtime.SetRetry(attempt);
            try
            {
                cancellationToken.ThrowIfCancellationRequested();
                return await ExecAsync(prepRes, cancellationToken).ConfigureAwait(false);
            }
            catch (Exception exc) when (exc is not OperationCanceledException)
            {
                lastError = exc;
                if (attempt == MaxRetries - 1)
                {
                    return await ExecFallbackAsync(prepRes, exc, cancellationToken).ConfigureAwait(false);
                }

                if (Wait > TimeSpan.Zero)
                {
                    await Task.Delay(Wait, cancellationToken).ConfigureAwait(false);
                }
            }
        }

        throw lastError ?? new FlowmaticException("execAsync failed without an exception");
    }

    internal virtual async Task<string?> RunInternalAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        var prepRes = await PrepAsync(shared, cancellationToken).ConfigureAwait(false);
        cancellationToken.ThrowIfCancellationRequested();
        var execRes = await ExecInternalAsync(prepRes, cancellationToken).ConfigureAwait(false);
        cancellationToken.ThrowIfCancellationRequested();
        return await PostAsync(shared, prepRes, execRes, cancellationToken).ConfigureAwait(false);
    }

    public async Task<string?> RunAsync(
        Dictionary<string, object?> shared,
        CancellationToken cancellationToken = default)
    {
        if (Runtime.Runtime.CurrentRunOrNull() is not null)
        {
            return await RunInternalAsync(shared, cancellationToken).ConfigureAwait(false);
        }

        var context = new RunContext(RunLimits.Default);
        return await Runtime.Runtime.WithRunAsync(context, () => RunInternalAsync(shared, cancellationToken))
            .ConfigureAwait(false);
    }

    internal override string? RunInternal(Dictionary<string, object?> shared)
    {
        throw new FlowConfigurationException("Use RunAsync for AsyncNode");
    }

    public override string? Run(Dictionary<string, object?> shared)
    {
        throw new FlowConfigurationException("Use RunAsync for AsyncNode");
    }
}
