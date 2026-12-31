using System.Runtime.ExceptionServices;

namespace Flowmatic;

internal static class ParallelWork
{
    public static async Task<T[]> WhenAllFailFastAsync<T>(
        IEnumerable<Func<CancellationToken, Task<T>>> starters,
        CancellationToken cancellationToken)
    {
        var work = starters.ToList();
        using var linked = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        Exception? primary = null;
        var gate = new object();
        var tasks = work.Select(start => RunOne(start)).ToArray();

        async Task<T> RunOne(Func<CancellationToken, Task<T>> start)
        {
            try
            {
                return await start(linked.Token).ConfigureAwait(false);
            }
            catch (Exception ex)
            {
                lock (gate)
                {
                    if (ex is not OperationCanceledException)
                    {
                        primary ??= ex;
                    }
                    else if (cancellationToken.IsCancellationRequested)
                    {
                        primary ??= ex;
                    }
                }

                linked.Cancel();
                throw;
            }
        }

        try
        {
            return await Task.WhenAll(tasks).ConfigureAwait(false);
        }
        catch
        {
            if (primary is not null)
            {
                ExceptionDispatchInfo.Capture(primary).Throw();
            }

            throw;
        }
    }
}
