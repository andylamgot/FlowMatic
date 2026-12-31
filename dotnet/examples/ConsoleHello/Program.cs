using Flowmatic;

var shared = HelloExample.Run();
Console.WriteLine(shared["message"]);

var branching = BranchingExample.Run(40);
Console.WriteLine($"branching result={branching["result"]} attempts={branching["attempts"]} score={branching["score"]}");

var total = MapReduceExample.Run(Enumerable.Range(0, 100).ToList());
Console.WriteLine($"map-reduce total={total}");

var workflow = await JsonWorkflowExample.RunAsync(forceFail: true);
Console.WriteLine($"json workflow answer={workflow["answer"]}");

public static class HelloExample
{
    public static Dictionary<string, object?> Run()
    {
        var shared = new Dictionary<string, object?>();
        new Flow(new HelloNode()).Run(shared);
        return shared;
    }
}

public sealed class HelloNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["message"] = "hello from Flowmatic";
        return shared["message"];
    }
}

public static class BranchingExample
{
    public static Dictionary<string, object?> Run(int initialScore)
    {
        var score = new ScoreNode();
        var pass = new PassNode();
        var retry = new RetryNode();
        (score - "pass").Then(pass);
        (score - "retry").Then(retry);
        retry.Then(score);
        var shared = new Dictionary<string, object?>
        {
            ["score"] = initialScore,
            ["attempts"] = 0,
        };
        new Flow(score).Run(shared);
        return shared;
    }
}

file sealed class ScoreNode : Node
{
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        var score = Convert.ToInt32(shared["score"]);
        return score >= 70 ? "pass" : "retry";
    }
}

file sealed class PassNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["result"] = "pass";
        return null;
    }
}

file sealed class RetryNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["score"] = Convert.ToInt32(shared["score"]) + 15;
        shared["attempts"] = Convert.ToInt32(shared["attempts"] ?? 0) + 1;
        return null;
    }
}

public static class MapReduceExample
{
    public static int Run(List<int> values)
    {
        var chunk = new ChunkSumNode();
        var reduce = new ReduceSumNode();
        chunk.Then(reduce);
        var shared = new Dictionary<string, object?> { ["values"] = values };
        new Flow(chunk).Run(shared);
        return Convert.ToInt32(shared["total"]);
    }
}

file sealed class ChunkSumNode : BatchNode
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        var values = (List<int>)shared["values"]!;
        return values.Chunk(10).Select(chunk => chunk.ToList()).ToList();
    }

    public override object? Exec(object? prepRes) => ((List<int>)prepRes!).Sum();

    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        shared["chunkSums"] = execRes;
        return "default";
    }
}

file sealed class ReduceSumNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        var chunks = (List<object?>)shared["chunkSums"]!;
        shared["total"] = chunks.Sum(chunk => Convert.ToInt32(chunk));
        return null;
    }
}

public static class JsonWorkflowExample
{
    public const string SampleWorkflow =
        """
        {"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
        """;

    public static async Task<Dictionary<string, object?>> RunAsync(bool forceFail)
    {
        var registry = new Flowmatic.Workflow.NodeRegistry()
            .Register("CloudLLM", spec => new ExampleCloudLlm(spec.GetProperty("model").GetString() ?? "gpt-4o"))
            .Register("LocalLLM", _ => new ExampleLocalLlm());
        var compiled = new Flowmatic.Workflow.WorkflowCompiler(registry).Compile(SampleWorkflow);
        var shared = new Dictionary<string, object?>
        {
            ["prompt"] = "ping",
            ["force_fail"] = forceFail,
        };
        await compiled.Flow.RunAsync(shared);
        return shared;
    }
}

file sealed class ExampleCloudLlm : AsyncNode
{
    private readonly string _model;

    public ExampleCloudLlm(string model) => _model = model;

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(shared);

    public override Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        var shared = (Dictionary<string, object?>)prepRes!;
        if (Equals(shared["force_fail"], true))
        {
            return Task.FromResult<object?>("FAIL");
        }

        shared["answer"] = $"cloud:{_model}:{shared["prompt"]}";
        return Task.FromResult<object?>("SUCCESS");
    }

    public override Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default) =>
        Task.FromResult(execRes as string);
}

file sealed class ExampleLocalLlm : AsyncNode
{
    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(shared);

    public override Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        var shared = (Dictionary<string, object?>)prepRes!;
        shared["answer"] = $"local:{shared["prompt"]}";
        return Task.FromResult<object?>("SUCCESS");
    }

    public override Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default) =>
        Task.FromResult(execRes as string);
}
