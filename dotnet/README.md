# Flowmatic for C# / .NET

This folder holds the .NET port of Flowmatic. The library lives in `src/Flowmatic` and targets `netstandard2.1` (Unity) and `net8.0`.

```bash
dotnet test Flowmatic.sln -c Release
dotnet run --project examples/ConsoleHello -c Release
dotnet run --project examples/AspNetApi -c Release
```

See [docs/csharp.md](../docs/csharp.md) for Unity notes, the JSON compiler, and API mapping from the Kotlin core.

Package metadata is NuGet-ready (`PackageId` `Flowmatic`). This repository does not publish the package.
