# ReverseMind

Built with Flowmatic: real product patterns.

Product: [andylamgot/reverse-mind](https://github.com/andylamgot/reverse-mind) · [live demo](https://reversemind.apps.grok.bot). Drop an `@handle`, meet their mind. The public README says an `@username` uses the public GitHub profile and events today. X timeline ingest is planned and not built.

This example is an agent with tools: fetch a public profile, fetch public posts, then write a labelled persona summary. Tools are mocked by default. Every summary is marked as an AI simulation, matching the product rule.

```mermaid
flowchart LR
  Decide -->|fetch_profile| Profile
  Decide -->|fetch_posts| Posts
  Decide -->|summarize| Summarize
  Profile --> Decide
  Posts --> Decide
  Summarize --> done[end]
```

## Run

```bash
./gradlew :cookbook:runReverseMind
```

Mock tools and mock LLM by default. Set `OPENAI_API_KEY` to use a real OpenAI-compatible model. Live GitHub ingest is left to the ReverseMind product.
