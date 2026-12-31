namespace Flowmatic;

public class FlowmaticException : Exception
{
    public FlowmaticException(string message, Exception? cause = null)
        : base(message, cause)
    {
    }
}

public sealed class FlowConfigurationException : FlowmaticException
{
    public FlowConfigurationException(string message)
        : base(message)
    {
    }
}

public sealed class WorkflowCompileException : FlowmaticException
{
    public WorkflowCompileException(string message)
        : base(message)
    {
    }
}

public sealed class FlowTimeoutException : FlowmaticException
{
    public FlowTimeoutException(string message)
        : base(message)
    {
    }
}

public sealed class MaxStepsExceededException : FlowmaticException
{
    public MaxStepsExceededException(string message)
        : base(message)
    {
    }
}
