using System.Text.Json;
using Flowmatic;
using Flowmatic.Workflow;

var builder = WebApplication.CreateBuilder(args);
var app = builder.Build();

app.MapGet("/health", () => Results.Json(new { ok = true, name = FlowmaticInfo.Name, version = FlowmaticInfo.Version }));

app.MapPost("/v1/run", async (HttpRequest request, CancellationToken cancellationToken) =>
{
    using var document = await JsonDocument.ParseAsync(request.Body, cancellationToken: cancellationToken);
    var root = document.RootElement;
    if (!root.TryGetProperty("workflow", out var workflow))
    {
        return Results.BadRequest(new { error = "workflow is required" });
    }

    var registry = new NodeRegistry()
        .Register("Echo", _ => new EchoNode())
        .Register("CloudLLM", spec => new CloudLlmNode(spec.TryGetProperty("model", out var model) ? model.GetString() ?? "gpt-4o" : "gpt-4o"))
        .Register("LocalLLM", _ => new LocalLlmNode());

    CompiledWorkflow compiled;
    try
    {
        compiled = new WorkflowCompiler(registry).Compile(workflow);
    }
    catch (WorkflowCompileException exc)
    {
        return Results.BadRequest(new { error = exc.Message });
    }

    var shared = root.TryGetProperty("input", out var input) && input.ValueKind == JsonValueKind.Object
        ? JsonValues.JsonObjectToShared(input)
        : new Dictionary<string, object?>();

    try
    {
        var last = await compiled.Flow.RunAsync(shared, compiled.Limits, cancellationToken);
        return Results.Json(new { last_action = last, shared });
    }
    catch (FlowTimeoutException exc)
    {
        return Results.Json(new { error = exc.Message }, statusCode: StatusCodes.Status504GatewayTimeout);
    }
    catch (MaxStepsExceededException exc)
    {
        return Results.Json(new { error = exc.Message }, statusCode: StatusCodes.Status409Conflict);
    }
});

app.Run();

public partial class Program;

file sealed class EchoNode : AsyncNode
{
    public override Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default)
    {
        shared["echo"] = shared.GetValueOrDefault("value");
        return Task.FromResult<string?>("SUCCESS");
    }
}

file sealed class CloudLlmNode : AsyncNode
{
    private readonly string _model;

    public CloudLlmNode(string model) => _model = model;

    public override Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default)
    {
        if (Equals(shared.GetValueOrDefault("force_fail"), true))
        {
            return Task.FromResult<string?>("FAIL");
        }

        shared["provider"] = "cloud";
        shared["answer"] = $"cloud:{_model}:{shared.GetValueOrDefault("prompt")}";
        return Task.FromResult<string?>("SUCCESS");
    }
}

file sealed class LocalLlmNode : AsyncNode
{
    public override Task<string?> PostAsync(
        Dictionary<string, object?> shared,
        object? prepRes,
        object? execRes,
        CancellationToken cancellationToken = default)
    {
        shared["provider"] = "local";
        shared["answer"] = $"local:{shared.GetValueOrDefault("prompt")}";
        return Task.FromResult<string?>("SUCCESS");
    }
}
