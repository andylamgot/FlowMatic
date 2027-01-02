# Flowmatic cookbook

Built with Flowmatic: real product patterns.

| Example | Pattern | Product |
| --- | --- | --- |
| [hello](hello/) | Single node flow | Flowmatic starter |
| [reverse-prompt](reverse-prompt/) | Workflow, retry, fallback, self-review | [Reverse Prompt](https://github.com/andylamgot/reverseprompt) |
| [reverse-courses](reverse-courses/) | Map-reduce | Pattern demo; no public reverseCourses repo found |
| [foreword](foreword/) | JSON-compiled multi-agent | Pattern demo; public predecessor [iHost](https://github.com/SIGDAO/ihost) |
| [reverse-mind](reverse-mind/) | Agent with tools | [ReverseMind](https://github.com/andylamgot/reverse-mind) |
| [sigdao-reward](sigdao-reward/) | HITL then mock payout | [Bettermi](https://github.com/SIGDAO/Bettermi), [iHashing](https://ihashing.hk) |

Every example runs offline with a deterministic mock LLM. Set `OPENAI_API_KEY` to use an OpenAI-compatible endpoint.

```bash
./gradlew :cookbook:jvmTest
./gradlew :cookbook:runHello
```
