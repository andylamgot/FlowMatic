# Reverse Prompt

Built with Flowmatic: real product patterns.

Product: [andylamgot/reverseprompt](https://github.com/andylamgot/reverseprompt) · [reverseprompt.app](https://reverseprompt.app). The public app analyses a GitHub repo or website and returns `### RECONSTRUCTED PROMPT` plus `### RECONSTRUCTED SKILL`. The GitHub analyser uses GLM-5.2.

This cookbook flow takes a **code snippet**, infers intent, reconstructs that prompt and skill, then self-reviews. The reconstruct node retries, then falls back to a local model.

```mermaid
flowchart LR
  InferIntent --> Reconstruct
  Reconstruct --> Review
  Review -->|revise| Reconstruct
  Review -->|accept| done[end]
```

## Run

```bash
./gradlew :cookbook:runReversePrompt
```

Optional real provider:

```bash
export OPENAI_API_KEY=...
export OPENAI_BASE_URL=https://api.openai.com/v1
./gradlew :cookbook:runReversePrompt
```

Without `OPENAI_API_KEY`, a deterministic mock LLM is used.
