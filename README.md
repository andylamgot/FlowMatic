# Flowmatic

Production Kotlin runtime for action-based workflows, with a JSON compiler and a Cloudflare Worker.

[Docs](https://andylamgot.github.io/FlowMatic/) · [Repository](https://github.com/andylamgot/FlowMatic)

## What it is

A node reads a shared store, runs compute, writes results, and returns an action. A flow follows those actions until an edge ends. The same core runs on the JVM and compiles to JavaScript for Cloudflare Workers. A C# / .NET port lives in [`dotnet/`](dotnet/).

## Quick start

JDK 17+ is required.

```bash
git clone https://github.com/andylamgot/FlowMatic.git
cd FlowMatic
./gradlew :core:jvmTest :examples:jvmTest
./gradlew :examples:runHello
```

```kotlin
val shared = mutableMapOf<String, Any?>()
Flow(HelloNode()).run(shared)
```

See [examples/](examples/) for branching, batch map-reduce, and JSON workflows.

## C# / .NET

```bash
cd dotnet
dotnet test Flowmatic.sln -c Release
dotnet run --project examples/ConsoleHello -c Release
```

The library targets `netstandard2.1` and `net8.0`. Details: [C# / .NET](https://andylamgot.github.io/FlowMatic/csharp/).

## Cloudflare

```bash
./gradlew :worker:assembleWorker
cd worker
npm install
npx wrangler deploy --dry-run
```

The Worker exposes `GET /health` and `POST /v1/run`. Set `OPENAI_API_KEY` with Wrangler secrets; do not commit keys. Details: [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/).

## Documentation

- [Home](https://andylamgot.github.io/FlowMatic/)
- [Core concepts](https://andylamgot.github.io/FlowMatic/core-concepts/)
- [JSON workflow schema](https://andylamgot.github.io/FlowMatic/json-workflow/)
- [Deploying on Cloudflare](https://andylamgot.github.io/FlowMatic/cloudflare/)
- [C# / .NET](https://andylamgot.github.io/FlowMatic/csharp/)
- [API reference](https://andylamgot.github.io/FlowMatic/api/)

## License

MIT. See [LICENSE](LICENSE).
