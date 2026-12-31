namespace Flowmatic;

public sealed class RunLimits
{
    public RunLimits(TimeSpan timeout, int maxSteps)
    {
        if (maxSteps < 1)
        {
            throw new ArgumentOutOfRangeException(nameof(maxSteps), "maxSteps must be >= 1");
        }

        if (timeout <= TimeSpan.Zero)
        {
            throw new ArgumentOutOfRangeException(nameof(timeout), "timeout must be positive");
        }

        Timeout = timeout;
        MaxSteps = maxSteps;
    }

    public TimeSpan Timeout { get; }

    public int MaxSteps { get; }

    public static RunLimits Default { get; } = new(TimeSpan.FromSeconds(30), 1_000);

    public static RunLimits UnlimitedForTests { get; } = new(TimeSpan.FromSeconds(300), 100_000);
}
