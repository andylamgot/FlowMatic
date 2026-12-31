using Flowmatic.Runtime;

namespace Flowmatic;

public class Node : BaseNode
{
    public Node(int maxRetries = 1, TimeSpan? wait = null)
    {
        if (maxRetries < 1)
        {
            throw new FlowConfigurationException("maxRetries must be >= 1");
        }

        MaxRetries = maxRetries;
        Wait = wait ?? TimeSpan.Zero;
    }

    public int MaxRetries { get; }

    public TimeSpan Wait { get; }

    public int CurRetry => Runtime.Runtime.CurrentRetry();

    public virtual object? ExecFallback(object? prepRes, Exception exc) => throw exc;

    internal override object? ExecInternal(object? prepRes)
    {
        Exception? lastError = null;
        for (var attempt = 0; attempt < MaxRetries; attempt++)
        {
            Runtime.Runtime.SetRetry(attempt);
            try
            {
                return Exec(prepRes);
            }
            catch (Exception exc)
            {
                lastError = exc;
                if (attempt == MaxRetries - 1)
                {
                    return ExecFallback(prepRes, exc);
                }

                if (Wait > TimeSpan.Zero)
                {
                    Thread.Sleep(Wait);
                }
            }
        }

        throw lastError ?? new FlowmaticException("exec failed without an exception");
    }
}
