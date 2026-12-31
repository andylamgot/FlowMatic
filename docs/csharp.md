# C# / .NET

Flowmatic ships a .NET library in [`dotnet/`](https://github.com/andylamgot/FlowMatic/tree/main/dotnet). The runtime matches the Kotlin core: nodes run `Prep` / `Exec` / `Post`, flows follow action-labelled edges, and the JSON compiler builds a graph from `start_node_id`, `nodes`, and `edges`.

The library multi-targets `netstandard2.1` and `net8.0`. `netstandard2.1` is the Unity-compatible surface. `net8.0` is the surface for console apps and ASP.NET.

## Build and test

.NET 8 SDK is required.

```bash
cd dotnet
dotnet test Flowmatic.sln -c Release
dotnet run --project examples/ConsoleHello -c Release
dotnet run --project examples/AspNetApi -c Release
```

The ASP.NET sample listens on `http://localhost:5088`:

- `GET /health`
- `POST /v1/run` with the same JSON body shape as the Cloudflare Worker

## Quick start

```csharp
using Flowmatic;

var shared = new Dictionary<string, object?>();
new Flow(new HelloNode()).Run(shared);

sealed class HelloNode : Node
{
    public override object? Prep(Dictionary<string, object?> shared)
    {
        shared["message"] = "hello from Flowmatic";
        return null;
    }
}
```

Named edges use `On` or the `-` operator:

```csharp
(review - "approved").Then(payment);
(review - "needs_revision").Then(revise);
revise.Then(review);
```

## Async

`AsyncNode`, `AsyncFlow`, `AsyncBatchNode`, `AsyncParallelBatchNode`, `AsyncBatchFlow`, and `AsyncParallelBatchFlow` use `Task` and `CancellationToken`. Call `RunAsync`, not `Run`, on async types.

`RunAsync` also accepts a `CancellationToken`. A cancelled caller token surfaces as `OperationCanceledException`. A run that exceeds `RunLimits.Timeout` still throws `FlowTimeoutException`. After a node returns, the runtime checks the timeout even if that node ignored the token. Parallel batch items and parallel batch-flow iterations cancel their siblings when one of them fails.

## JSON compiler

```csharp
var registry = new NodeRegistry()
    .Register("CloudLLM", spec => new CloudLlm(spec.GetProperty("model").GetString() ?? "gpt-4o"))
    .Register("LocalLLM", _ => new LocalLlm());

var compiled = new WorkflowCompiler(registry).Compile(definitionJson);
await compiled.Flow.RunAsync(shared);
```

Factories receive a cloned `JsonElement` and must copy any fields they keep. Compilation throws `WorkflowCompileException` for a missing start node, dangling edges, duplicate ids, empty node lists, invalid JSON, unknown types, and a non-array `edges` value. Numeric edge targets are accepted as node ids. A `null` edge target ends the run for that action. JSON integers written in scientific notation, such as `1e2`, become 64-bit integers, matching the Kotlin compiler.

`CompileSync` returns a sync `Flow` over the same wired nodes.

## Unity

Unity 2021.2 and later can load the `netstandard2.1` build.

1. `dotnet build src/Flowmatic/Flowmatic.csproj -c Release -f netstandard2.1`
2. Copy `Flowmatic.dll` into `Assets/Plugins/`.
3. If you compile JSON workflows, also copy the `System.Text.Json` dependency DLLs from the NuGet package (`lib/netstandard2.0`): `System.Text.Json.dll`, `System.Text.Encodings.Web.dll`, `System.Runtime.CompilerServices.Unsafe.dll`, and `Microsoft.Bcl.AsyncInterfaces.dll`.
4. Keep Api Compatibility Level at `.NET Standard 2.1`.
5. See [`dotnet/examples/Unity/FlowmaticHello.cs`](https://github.com/andylamgot/FlowMatic/blob/main/dotnet/examples/Unity/FlowmaticHello.cs).

Prefer the sync `Flow.Run` path on the Unity main thread. After `await`, return to the main thread before calling Unity APIs.

The compiler uses `JsonDocument` rather than reflection-based serializers, which is the safer path for IL2CPP. Unity 6 may pin its own `System.Text.Json`; keep one copy of that assembly in the player.

This repository does not include a Unity Editor project. Compatibility notes come from Unity's documented `.NET Standard 2.1` profile and a `netstandard2.1` build of this library.

## Package

`src/Flowmatic/Flowmatic.csproj` is NuGet-ready (`PackageId` `Flowmatic`, version `0.1.0`). The package is not published from this repository.

`net8.0` uses the shared-framework `System.Text.Json`. `netstandard2.1` depends on the `System.Text.Json` package. There are no other runtime dependencies.

## Mapping from Kotlin

| Kotlin | C# |
| --- | --- |
| `SharedStore` | `Dictionary<string, object?>` |
| `then` | `Then` |
| `- "action" then` | `(node - "action").Then(...)` or `node.On("action").Then(...)` |
| `run` / `runAsync` | `Run` / `RunAsync` |
| `curRetry` | `CurRetry` |
| `Duration` wait | `TimeSpan` wait |

Per-run params and retry counters live in `AsyncLocal` storage so concurrent tenants can share one compiled graph.

## Guardrails

`RunLimits` defaults to a 30 second timeout and 1,000 steps. Exceeding them throws `FlowTimeoutException` or `MaxStepsExceededException`.
