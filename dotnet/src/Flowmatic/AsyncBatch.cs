using Flowmatic.Runtime;

namespace Flowmatic;

public class AsyncBatchNode : AsyncNode
{
    public AsyncBatchNode(int maxRetries = 1, TimeSpan? wait = null)
        : base(maxRetries, wait)
    {
    }

    internal override async Task<object?> ExecInternalAsync(object? prepRes, CancellationToken cancellationToken)
    {
        var items = BatchHelpers.AsItemList(prepRes);
        var results = new List<object?>(items.Count);
        foreach (var item in items)
        {
            results.Add(await Runtime.Runtime.WithFreshRetryAsync(
                () => base.ExecInternalAsync(item, cancellationToken)).ConfigureAwait(false));
        }

        return results;
    }
}

public class AsyncParallelBatchNode : AsyncNode
{
    public AsyncParallelBatchNode(int maxRetries = 1, TimeSpan? wait = null)
        : base(maxRetries, wait)
    {
    }

    internal override async Task<object?> ExecInternalAsync(object? prepRes, CancellationToken cancellationToken)
    {
        var items = BatchHelpers.AsItemList(prepRes);
        var tasks = items.Select(item => Runtime.Runtime.WithFreshRetryAsync(
            () => ExecInternalAsyncItem(item, cancellationToken)));
        var results = await Task.WhenAll(tasks).ConfigureAwait(false);
        return results.ToList();
    }

    private Task<object?> ExecInternalAsyncItem(object? item, CancellationToken cancellationToken) =>
        base.ExecInternalAsync(item, cancellationToken);
}
