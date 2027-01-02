# Contributing

1. Branch from `main`.
2. Keep the Kotlin core small. Add behaviour in nodes and flows, not in a new framework layer.
3. Add or update tests for runtime changes. Cookbook examples must stay deterministic offline.
4. Run the checks in [AGENTS.md](AGENTS.md).
5. Open a pull request against `main`.

Do not commit API keys, Wrangler secrets, or `.dev.vars`.
