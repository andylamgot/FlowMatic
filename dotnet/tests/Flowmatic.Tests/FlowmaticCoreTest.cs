using System.Text.Json;
using Flowmatic.Workflow;
using Xunit;

namespace Flowmatic.Tests;

public class FlowmaticCoreTest
{
    [Fact]
    public void SequenceAndBranching()
    {
        var shared = new Dictionary<string, object?>();
        var start = new NumberNode(5);
        var check = new CheckPositiveNode();
        var addPositive = new AddNode(10);
        var addNegative = new AddNode(-20);
        start.Then(check);
        (check - "positive").Then(addPositive);
        (check - "negative").Then(addNegative);

        var last = new Flow(start).Run(shared);
        Assert.Equal(15, shared["current"]);
        Assert.Null(last);
    }

    [Fact]
    public void NestedFlowPropagatesAction()
    {
        var shared = new Dictionary<string, object?>();
        var innerStart = new NumberNode(100);
        var innerEnd = new SignalNode("inner_done");
        innerStart.Then(innerEnd);
        var inner = new Flow(innerStart);
        var pathB = new PathNode("B");
        (inner - "inner_done").Then(pathB);
        var last = new Flow(inner).Run(shared);
        Assert.Equal("B", shared["path"]);
        Assert.Null(last);
    }

    [Fact]
    public void RetriesThenFallback()
    {
        var node = new FallbackNode(shouldFail: true, maxRetries: 3);
        var shared = new Dictionary<string, object?>();
        node.Run(shared);
        Assert.Equal(3, node.Attempts);
        Assert.Equal("fallback", shared["result"]);
    }

    [Fact]
    public void MaxRetriesBelowOneRejected()
    {
        Assert.Throws<FlowConfigurationException>(() => new Node(maxRetries: 0));
        Assert.Throws<FlowConfigurationException>(() => new AsyncNode(maxRetries: -1));
    }

    [Fact]
    public async Task MissingStartNodeRejected()
    {
        Assert.Throws<FlowConfigurationException>(() => new Flow().Run(new Dictionary<string, object?>()));
        await Assert.ThrowsAsync<FlowConfigurationException>(() => new AsyncFlow().RunAsync(new Dictionary<string, object?>()));
    }

    [Fact]
    public void BatchNodeTreatsNullPrepAsEmpty()
    {
        var node = new NullPrepBatchNode();
        var shared = new Dictionary<string, object?>();
        node.Run(shared);
        Assert.Equal(new List<object?>(), shared["results"]);
    }

    [Fact]
    public async Task AsyncBatchTreatsNullPrepAsEmpty()
    {
        var node = new NullPrepAsyncBatchNode();
        var shared = new Dictionary<string, object?>();
        await node.RunAsync(shared);
        Assert.Equal(new List<object?>(), shared["results"]);
    }

    [Fact]
    public async Task ParallelBatchTreatsNullPrepAsEmpty()
    {
        var node = new NullPrepParallelBatchNode();
        var shared = new Dictionary<string, object?>();
        await node.RunAsync(shared);
        Assert.Equal(new List<object?>(), shared["results"]);
    }

    [Fact]
    public void SetParamsCopiesInput()
    {
        var node = new Node();
        var parameters = new Dictionary<string, object?> { ["k"] = "v" };
        node.SetParams(parameters);
        parameters["k"] = "mutated";
        Assert.Equal("v", node.Params["k"]);
    }

    [Fact]
    public void ParamsDoNotLeakAcrossNodesOrRuns()
    {
        var mutator = new MutatorNode();
        var reader = new ReaderNode();
        mutator.Then(reader);
        var flow = new Flow(mutator);
        flow.SetParams(new Dictionary<string, object?> { ["id"] = 1 });
        var shared = new Dictionary<string, object?>();
        flow.Run(shared);
        Assert.Equal(new Dictionary<string, object?> { ["id"] = 1 }, shared["later"]);
        Assert.Equal(1, flow.Params["id"]);

        var capture = new CaptureParamsNode();
        var reuse = new Flow(capture);
        var reuseShared = new Dictionary<string, object?>();
        reuse.SetParams(new Dictionary<string, object?> { ["run"] = 1 });
        reuse.Run(reuseShared);
        reuse.SetParams(new Dictionary<string, object?> { ["run"] = 2 });
        reuse.Run(reuseShared);
        Assert.Equal(
            new[]
            {
                new Dictionary<string, object?> { ["run"] = 1 },
                new Dictionary<string, object?> { ["run"] = 2 },
            },
            reuseShared["runs"]);
        Assert.Empty(capture.Params);
    }

    [Fact]
    public async Task ParallelRetriesAreIsolatedPerItem()
    {
        var node = new ParallelAlwaysFail();
        await Assert.ThrowsAsync<InvalidOperationException>(() => node.RunAsync(new Dictionary<string, object?>()));
        Assert.Equal(new[] { 0, 1, 2 }, node.Attempts);
        Assert.Equal(new[] { 0, 1, 2 }, node.Seen);
    }

    [Fact]
    public async Task ParallelFlakyItemsRetryIndependently()
    {
        var node = new ParallelFlaky(new Dictionary<string, List<(long DelayMs, bool Ok)>>
        {
            ["A"] = new() { (50, false), (0, true) },
            ["B"] = new() { (10, false), (10, false), (20, true) },
        });
        var shared = new Dictionary<string, object?>();
        await node.RunAsync(shared);
        Assert.Equal(new[] { "A", "B" }, shared["results"]);
        Assert.Equal(new[] { 0, 1 }, node.Calls["A"]);
        Assert.Equal(new[] { 0, 1, 2 }, node.Calls["B"]);
    }

    [Fact]
    public async Task ConcurrentTenantsDoNotLeakSharedState()
    {
        var tasks = Enumerable.Range(1, 20).Select(index => Task.Run(() =>
        {
            var shared = new Dictionary<string, object?>();
            var local = new Flow(new TenantNode(index));
            local.Run(shared);
            return shared;
        }));
        var results = await Task.WhenAll(tasks);
        for (var i = 0; i < results.Length; i++)
        {
            Assert.Equal($"t{i + 1}", results[i]["tenant"]);
        }

        var compiled = Compiler().Compile(
            """
            {"start_node_id":"echo","nodes":[{"id":"echo","type":"Echo"}],"edges":[{"source":"echo","action":"SUCCESS","target":null}]}
            """);
        var compiledTasks = Enumerable.Range(1, 16).Select(async index =>
        {
            var shared = new Dictionary<string, object?>
            {
                ["tenant"] = $"tenant-{index}",
                ["value"] = index,
            };
            await compiled.Flow.RunAsync(shared);
            return shared;
        });
        var compiledResults = await Task.WhenAll(compiledTasks);
        for (var i = 0; i < compiledResults.Length; i++)
        {
            Assert.Equal($"tenant-{i + 1}", compiledResults[i]["tenant"]);
            Assert.Equal(i + 1, Convert.ToInt32(compiledResults[i]["echo"]));
        }
    }

    [Fact]
    public async Task ConcurrentRunsOnSharedCompiledGraphKeepParamsIsolated()
    {
        var writer = new ParamEchoNode();
        var flow = new AsyncFlow(writer);
        flow.SetParams(new Dictionary<string, object?> { ["scope"] = "shared-graph" });
        var tasks = Enumerable.Range(1, 24).Select(async index =>
        {
            var shared = new Dictionary<string, object?> { ["tenant"] = $"t{index}" };
            await flow.RunAsync(shared);
            return shared;
        });
        var results = await Task.WhenAll(tasks);
        for (var i = 0; i < results.Length; i++)
        {
            Assert.Equal($"t{i + 1}", results[i]["seenTenant"]);
            Assert.Equal("shared-graph", results[i]["scope"]);
        }
    }

    [Fact]
    public async Task JsonCompilerBuildsRunnableFlowAndNullTargetEndsRun()
    {
        var compiled = Compiler().Compile(
            """
            {"start_node_id":"primary_cloud_ai","nodes":[{"id":"primary_cloud_ai","type":"CloudLLM","model":"gpt-4o"},{"id":"local_backup_ai","type":"LocalLLM"}],"edges":[{"source":"primary_cloud_ai","action":"SUCCESS","target":null},{"source":"primary_cloud_ai","action":"FAIL","target":"local_backup_ai"},{"source":"local_backup_ai","action":"SUCCESS","target":null}]}
            """);
        var shared = new Dictionary<string, object?> { ["prompt"] = "hello", ["force_fail"] = true };
        var last = await compiled.Flow.RunAsync(shared);
        Assert.Equal("SUCCESS", last);
        Assert.Equal("local", shared["provider"]);
        Assert.Equal("gpt-4o", ((CloudLlmNode)compiled.Nodes["primary_cloud_ai"]).Model);
    }

    [Fact]
    public void JsonCompilerRejectsMissingStartDanglingEdgeAndUnknownType()
    {
        var compiler = Compiler();
        var missingStart = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"nodes":[{"id":"a","type":"Echo"}],"edges":[]}"""));
        Assert.Contains("start_node_id", missingStart.Message);

        var unknownStart = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"missing","nodes":[{"id":"a","type":"Echo"}],"edges":[]}"""));
        Assert.Contains("does not match any node", unknownStart.Message);

        var dangling = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile(
                """{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":[{"source":"a","action":"SUCCESS","target":"ghost"}]}"""));
        Assert.Contains("Dangling edge", dangling.Message);

        var unknownType = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"a","nodes":[{"id":"a","type":"Nope"}],"edges":[]}"""));
        Assert.Contains("Unknown node type", unknownType.Message);
    }

    [Fact]
    public void JsonCompilerRejectsDuplicateIdsEmptyNodesAndInvalidJson()
    {
        var compiler = Compiler();
        var duplicate = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"},{"id":"a","type":"Echo"}],"edges":[]}"""));
        Assert.Contains("Duplicate node id", duplicate.Message);

        var empty = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"a","nodes":[],"edges":[]}"""));
        Assert.Contains("no nodes", empty.Message);

        var invalid = Assert.Throws<WorkflowCompileException>(() => compiler.Compile("{"));
        Assert.Contains("invalid", invalid.Message);
    }

    [Fact]
    public void MaxStepsStopsCyclicFlow()
    {
        var loop = new LoopNode();
        (loop - "again").Then(loop);
        var flow = new Flow(loop, new RunLimits(TimeSpan.FromSeconds(5), 8));
        var error = Assert.Throws<MaxStepsExceededException>(() => flow.Run(new Dictionary<string, object?>()));
        Assert.Contains("maxSteps=8", error.Message);
    }

    [Fact]
    public async Task TimeoutStopsSlowAsyncFlow()
    {
        var slow = new SlowLoopNode();
        (slow - "again").Then(slow);
        var flow = new AsyncFlow(slow, new RunLimits(TimeSpan.FromMilliseconds(50), 100));
        await Assert.ThrowsAsync<FlowTimeoutException>(() => flow.RunAsync(new Dictionary<string, object?>()));
    }

    [Fact]
    public async Task BatchFlowAndAsyncBatchFlowProcessItems()
    {
        var process = new DoubleProcessNode();
        var batch = new InputBatchFlow(process);
        var shared = new Dictionary<string, object?>
        {
            ["input"] = new Dictionary<string, int> { ["a"] = 1, ["b"] = 2 },
        };
        batch.Run(shared);
        Assert.Equal(new Dictionary<string, int> { ["a"] = 2, ["b"] = 4 }, shared["results"]);

        var asyncProcess = new TripleProcessNode();
        var asyncBatch = new InputAsyncBatchFlow(asyncProcess);
        await asyncBatch.RunAsync(shared);
        Assert.Equal(new Dictionary<string, int> { ["a"] = 3, ["b"] = 6 }, shared["asyncResults"]);
    }

    [Fact]
    public void UnknownActionDoesNotFollowDefaultEdge()
    {
        var start = new UnknownActionNode();
        var after = new AfterNode();
        start.Then(after);
        var shared = new Dictionary<string, object?>();
        var last = new Flow(start).Run(shared);
        Assert.Equal("nope", last);
        Assert.False(shared.ContainsKey("after"));
    }

    [Fact]
    public void StringPrepIsASingleBatchItem()
    {
        var node = new StringBatchNode();
        var shared = new Dictionary<string, object?> { ["text"] = "ab" };
        node.Run(shared);
        Assert.Equal(new List<object?> { "ab" }, shared["results"]);
    }

    [Fact]
    public void CompileSyncRunsWiredGraph()
    {
        var compiled = Compiler().CompileSync(
            """{"start_node_id":"echo","nodes":[{"id":"echo","type":"SyncEcho"}],"edges":[{"source":"echo","action":"SUCCESS","target":null}]}""");
        var shared = new Dictionary<string, object?> { ["value"] = 7 };
        compiled.Run(shared);
        Assert.Equal(7, shared["echo"]);
    }

    [Fact]
    public async Task CancellationStopsAsyncFlow()
    {
        using var cts = new CancellationTokenSource();
        var node = new CancelNode(cts);
        var flow = new AsyncFlow(node, RunLimits.UnlimitedForTests);
        cts.CancelAfter(20);
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => flow.RunAsync(new Dictionary<string, object?>(), cts.Token));
    }

    [Fact]
    public void WaitPausesBetweenRetries()
    {
        var node = new FallbackNode(shouldFail: true, maxRetries: 2, wait: TimeSpan.FromMilliseconds(40));
        var started = DateTime.UtcNow;
        node.Run(new Dictionary<string, object?>());
        Assert.True(DateTime.UtcNow - started >= TimeSpan.FromMilliseconds(35));
        Assert.Equal(2, node.Attempts);
    }

    [Fact]
    public void LibraryIdentity()
    {
        Assert.Equal("Flowmatic", FlowmaticInfo.Name);
        Assert.Equal("0.1.0", FlowmaticInfo.Version);
    }

    [Fact]
    public void JsonCompilerRejectsNonArrayEdges()
    {
        var compiler = Compiler();
        var objectEdges = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":{"source":"a","target":null}}"""));
        Assert.Contains("edges must be an array", objectEdges.Message);

        var nullEdges = Assert.Throws<WorkflowCompileException>(() =>
            compiler.Compile("""{"start_node_id":"a","nodes":[{"id":"a","type":"Echo"}],"edges":null}"""));
        Assert.Contains("edges must be an array", nullEdges.Message);
    }

    [Fact]
    public async Task JsonCompilerAcceptsNumericEdgeTargets()
    {
        var registry = new NodeRegistry()
            .Register("Mark", spec => new MarkIdNode(spec.GetProperty("key").GetString() ?? "mark"))
            .Register("After", _ => new AfterNode());
        var compiled = new WorkflowCompiler(registry).Compile(
            """{"start_node_id":"1","nodes":[{"id":"1","type":"Mark","key":"start"},{"id":"2","type":"After"}],"edges":[{"source":"1","action":"default","target":2}]}""");
        var shared = new Dictionary<string, object?>();
        await compiled.Flow.RunAsync(shared);
        Assert.Equal(true, shared["after"]);
    }

    [Fact]
    public void JsonScientificNotationIntegersMatchKotlin()
    {
        using var document = JsonDocument.Parse("""{"n":1e2,"plain":100,"decimal":1.0e2}""");
        var shared = JsonValues.JsonObjectToShared(document.RootElement);
        Assert.Equal(100L, shared["n"]);
        Assert.Equal(100L, shared["plain"]);
        Assert.Equal(100.0, shared["decimal"]);
    }

    [Fact]
    public async Task TimeoutMsScientificNotationIsApplied()
    {
        var registry = new NodeRegistry().Register("Slow", _ => new IgnoreTokenDelayNode(TimeSpan.FromMilliseconds(250)));
        var compiled = new WorkflowCompiler(registry).Compile(
            """{"start_node_id":"slow","nodes":[{"id":"slow","type":"Slow"}],"timeout_ms":1e2,"max_steps":10}""");
        Assert.Equal(100, compiled.Limits.Timeout.TotalMilliseconds);
        await Assert.ThrowsAsync<FlowTimeoutException>(() => compiled.Flow.RunAsync(new Dictionary<string, object?>()));
    }

    [Fact]
    public async Task TimeoutStopsNodeThatIgnoresCancellationToken()
    {
        var node = new IgnoreTokenDelayNode(TimeSpan.FromMilliseconds(200));
        var flow = new AsyncFlow(node, new RunLimits(TimeSpan.FromMilliseconds(50), 100));
        var shared = new Dictionary<string, object?>();
        await Assert.ThrowsAsync<FlowTimeoutException>(() => flow.RunAsync(shared));
        Assert.False(shared.ContainsKey("done"));
    }

    [Fact]
    public async Task ParallelBatchCancelsSiblingsWhenOneItemFails()
    {
        var node = new FailAndSlowParallelNode();
        var error = await Assert.ThrowsAsync<InvalidOperationException>(() => node.RunAsync(new Dictionary<string, object?>()));
        Assert.Equal("fail-fast", error.Message);
        Assert.False(node.SlowFinished);
    }

    [Fact]
    public async Task ParallelBatchFlowCancelsSiblingsWhenOneIterationFails()
    {
        var slow = new FailOrSlowMarkNode();
        var batch = new FailAndSlowParallelBatchFlow(slow);
        var shared = new Dictionary<string, object?>();
        var error = await Assert.ThrowsAsync<InvalidOperationException>(() => batch.RunAsync(shared));
        Assert.Equal("fail-fast", error.Message);
        Assert.False(shared.ContainsKey("slow"));
    }

    private static WorkflowCompiler Compiler()
    {
        var registry = new NodeRegistry()
            .Register("Echo", _ => new EchoNode())
            .Register("SyncEcho", _ => new SyncEchoNode())
            .Register("CloudLLM", spec => new CloudLlmNode(spec.TryGetProperty("model", out var model) ? model.GetString() ?? "gpt-4o" : "gpt-4o"))
            .Register("LocalLLM", _ => new LocalLlmNode());
        return new WorkflowCompiler(registry);
    }
}

file sealed class NumberNode : Node
{
    private readonly int _number;
    public NumberNode(int number) => _number = number;
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["current"] = _number;
        return null;
    }
}

file sealed class AddNode : Node
{
    private readonly int _number;
    public AddNode(int number) => _number = number;
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["current"] = Convert.ToInt32(shared["current"]) + _number;
        return null;
    }
}

file sealed class CheckPositiveNode : Node
{
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) =>
        Convert.ToInt32(shared["current"]) >= 0 ? "positive" : "negative";
}

file sealed class SignalNode : Node
{
    private readonly string _signal;
    public SignalNode(string signal) => _signal = signal;
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) => _signal;
}

file sealed class PathNode : Node
{
    private readonly string _path;
    public PathNode(string path) => _path = path;
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["path"] = _path;
        return null;
    }
}

file sealed class FallbackNode : Node
{
    private readonly bool _shouldFail;
    public FallbackNode(bool shouldFail, int maxRetries, TimeSpan? wait = null)
        : base(maxRetries, wait)
    {
        _shouldFail = shouldFail;
    }

    public int Attempts { get; private set; }

    public override object? Exec(object? prepRes)
    {
        Attempts += 1;
        if (_shouldFail)
        {
            throw new InvalidOperationException("Intentional failure");
        }

        return "success";
    }

    public override object? ExecFallback(object? prepRes, Exception exc) => "fallback";

    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        shared["result"] = execRes;
        return null;
    }
}

file sealed class NullPrepBatchNode : BatchNode
{
    public override object? Exec(object? prepRes) => prepRes;
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        shared["results"] = execRes;
        return null;
    }
}

file sealed class NullPrepAsyncBatchNode : AsyncBatchNode
{
    public override Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default) =>
        Task.FromResult(prepRes);

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["results"] = execRes;
        return Task.FromResult<string?>(null);
    }
}

file sealed class NullPrepParallelBatchNode : AsyncParallelBatchNode
{
    public override Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default) =>
        Task.FromResult(prepRes);

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["results"] = execRes;
        return Task.FromResult<string?>(null);
    }
}

file sealed class MutatorNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        Params["seen"] = "mutator";
        return null;
    }
}

file sealed class ReaderNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["later"] = new Dictionary<string, object?>(Params);
        return null;
    }
}

file sealed class CaptureParamsNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        if (!shared.TryGetValue("runs", out var existing) || existing is not List<Dictionary<string, object?>> runs)
        {
            runs = new List<Dictionary<string, object?>>();
            shared["runs"] = runs;
        }

        runs.Add(new Dictionary<string, object?>(Params));
        return null;
    }
}

file sealed class ParallelAlwaysFail : AsyncParallelBatchNode
{
    public ParallelAlwaysFail() : base(maxRetries: 3)
    {
    }

    public List<int> Attempts { get; } = new();
    public List<int> Seen { get; } = new();

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(new List<string> { "bad", "late" });

    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        if (Equals(prepRes, "late"))
        {
            await Task.Delay(50, cancellationToken);
            return "ok";
        }

        var number = CurRetry;
        lock (Attempts)
        {
            Attempts.Add(number);
        }

        if (number == 2)
        {
            await Task.Delay(10, cancellationToken);
        }

        lock (Seen)
        {
            Seen.Add(CurRetry);
        }

        throw new InvalidOperationException("bad");
    }
}

file sealed class ParallelFlaky : AsyncParallelBatchNode
{
    private readonly Dictionary<string, List<(long DelayMs, bool Ok)>> _plan;

    public ParallelFlaky(Dictionary<string, List<(long DelayMs, bool Ok)>> plan) : base(maxRetries: 3)
    {
        _plan = plan;
        Calls = plan.Keys.ToDictionary(key => key, _ => new List<int>());
    }

    public Dictionary<string, List<int>> Calls { get; }

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(_plan.Keys.ToList());

    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        var item = (string)prepRes!;
        int index;
        lock (Calls)
        {
            index = Calls[item].Count;
        }

        var step = _plan[item][index];
        await Task.Delay(TimeSpan.FromMilliseconds(step.DelayMs), cancellationToken);
        lock (Calls)
        {
            Calls[item].Add(CurRetry);
        }

        if (!step.Ok)
        {
            throw new InvalidOperationException(item);
        }

        return item;
    }

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["results"] = execRes;
        return Task.FromResult<string?>(null);
    }
}

file sealed class TenantNode : Node
{
    private readonly int _index;
    public TenantNode(int index) => _index = index;
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["tenant"] = $"t{_index}";
        return null;
    }
}

file sealed class ParamEchoNode : AsyncNode
{
    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["seenTenant"] = shared["tenant"];
        shared["scope"] = Params.GetValueOrDefault("scope");
        return Task.FromResult<string?>(null);
    }
}

file sealed class EchoNode : AsyncNode
{
    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["echo"] = shared["value"];
        return Task.FromResult<string?>("SUCCESS");
    }
}

file sealed class SyncEchoNode : Node
{
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        shared["echo"] = shared["value"];
        return "SUCCESS";
    }
}

file sealed class CloudLlmNode : AsyncNode
{
    public CloudLlmNode(string model) => Model = model;
    public string Model { get; }

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        if (Equals(shared["force_fail"], true))
        {
            return Task.FromResult<string?>("FAIL");
        }

        shared["provider"] = "cloud";
        shared["answer"] = $"cloud:{Model}:{shared["prompt"]}";
        return Task.FromResult<string?>("SUCCESS");
    }
}

file sealed class LocalLlmNode : AsyncNode
{
    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["provider"] = "local";
        shared["answer"] = $"local:{shared["prompt"]}";
        return Task.FromResult<string?>("SUCCESS");
    }
}

file sealed class LoopNode : Node
{
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) => "again";
}

file sealed class SlowLoopNode : AsyncNode
{
    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        await Task.Delay(200, cancellationToken);
        return "ok";
    }

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default) =>
        Task.FromResult<string?>("again");
}

file sealed class DoubleProcessNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        var key = (string)Params["key"]!;
        var input = (Dictionary<string, int>)shared["input"]!;
        if (!shared.TryGetValue("results", out var existing) || existing is not Dictionary<string, int> results)
        {
            results = new Dictionary<string, int>();
            shared["results"] = results;
        }

        results[key] = input[key] * 2;
        return null;
    }
}

file sealed class InputBatchFlow : BatchFlow
{
    public InputBatchFlow(BaseNode start) : base(start)
    {
    }

    public override object? Prep(Dictionary<string, object?> shared)
    {
        var input = (Dictionary<string, int>)shared["input"]!;
        return input.Keys.Select(key => new Dictionary<string, object?> { ["key"] = key }).ToList();
    }
}

file sealed class TripleProcessNode : AsyncNode
{
    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default)
    {
        var key = (string)Params["key"]!;
        var input = (Dictionary<string, int>)shared["input"]!;
        if (!shared.TryGetValue("asyncResults", out var existing) || existing is not Dictionary<string, int> results)
        {
            results = new Dictionary<string, int>();
            shared["asyncResults"] = results;
        }

        results[key] = input[key] * 3;
        return Task.FromResult<object?>(null);
    }
}

file sealed class InputAsyncBatchFlow : AsyncBatchFlow
{
    public InputAsyncBatchFlow(BaseNode start) : base(start)
    {
    }

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default)
    {
        var input = (Dictionary<string, int>)shared["input"]!;
        return Task.FromResult<object?>(input.Keys.Select(key => new Dictionary<string, object?> { ["key"] = key }).ToList());
    }
}

file sealed class UnknownActionNode : Node
{
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes) => "nope";
}

file sealed class AfterNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["after"] = true;
        return null;
    }
}

file sealed class StringBatchNode : BatchNode
{
    public override object? Prep(Dictionary<string, object?> shared) => shared["text"];
    public override object? Exec(object? prepRes) => prepRes;
    public override string? Post(Dictionary<string, object?> shared, object? prepRes, object? execRes)
    {
        shared["results"] = execRes;
        return null;
    }
}

file sealed class CancelNode : AsyncNode
{
    public CancelNode(CancellationTokenSource cts)
    {
        _ = cts;
    }

    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        await Task.Delay(500, cancellationToken);
        return "ok";
    }
}

file sealed class MarkIdNode : Node
{
    private readonly string _key;
    public MarkIdNode(string key) => _key = key;
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared[_key] = true;
        return null;
    }
}

file sealed class IgnoreTokenDelayNode : AsyncNode
{
    private readonly TimeSpan _delay;
    public IgnoreTokenDelayNode(TimeSpan delay) => _delay = delay;

    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        await Task.Delay(_delay);
        return "ok";
    }

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        shared["done"] = true;
        return Task.FromResult<string?>(null);
    }
}

file sealed class FailAndSlowParallelNode : AsyncParallelBatchNode
{
    public bool SlowFinished { get; private set; }

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(new List<string> { "fail", "slow" });

    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        if (Equals(prepRes, "fail"))
        {
            throw new InvalidOperationException("fail-fast");
        }

        await Task.Delay(150, cancellationToken);
        SlowFinished = true;
        return "slow";
    }
}

file sealed class FailOrSlowMarkNode : AsyncNode
{
    public override async Task<object?> ExecAsync(object? prepRes, CancellationToken cancellationToken = default)
    {
        if (Equals(Params.GetValueOrDefault("kind"), "fail"))
        {
            throw new InvalidOperationException("fail-fast");
        }

        await Task.Delay(150, cancellationToken);
        return "ok";
    }

    public override Task<string?> PostAsync(Dictionary<string, object?> shared, object? prepRes, object? execRes, CancellationToken cancellationToken = default)
    {
        if (Equals(Params.GetValueOrDefault("kind"), "slow"))
        {
            shared["slow"] = true;
        }

        return Task.FromResult<string?>(null);
    }
}

file sealed class FailAndSlowParallelBatchFlow : AsyncParallelBatchFlow
{
    public FailAndSlowParallelBatchFlow(BaseNode start) : base(start)
    {
    }

    public override Task<object?> PrepAsync(Dictionary<string, object?> shared, CancellationToken cancellationToken = default) =>
        Task.FromResult<object?>(new List<Dictionary<string, object?>>
        {
            new() { ["kind"] = "fail" },
            new() { ["kind"] = "slow" },
        });
}
