# Unity usage

Flowmatic targets `netstandard2.1`, which Unity 2021.2 and later can load as a managed plugin.

1. Build the library: `dotnet build src/Flowmatic/Flowmatic.csproj -c Release -f netstandard2.1`
2. Copy `src/Flowmatic/bin/Release/netstandard2.1/Flowmatic.dll` into `Assets/Plugins/`.
3. Copy the `System.Text.Json` dependency DLLs from the NuGet package (`lib/netstandard2.0`) if the workflow compiler is used: `System.Text.Json.dll`, `System.Text.Encodings.Web.dll`, `System.Runtime.CompilerServices.Unsafe.dll`, `Microsoft.Bcl.AsyncInterfaces.dll`.
4. Keep **Api Compatibility Level** at `.NET Standard 2.1`.
5. Drop `FlowmaticHello.cs` onto a GameObject.

Use the sync `Flow.Run` path on the Unity main thread. `AsyncFlow.RunAsync` works with Unity's synchronization context; hop back to the main thread before calling Unity APIs.

Unity 6 can pin its own `System.Text.Json`. Prefer the editor's copy when a CS1705 version conflict appears. This sample does not ship a full Unity project.
