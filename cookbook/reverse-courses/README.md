# reverseCourses (codebase2course)

Built with Flowmatic: real product patterns.

No public `reverseCourses` or `codebase2course` repository was found under `andylamgot`, `SIGDAO`, or `IHASHING-ACADEMY`. This example follows only the requested pattern: map-reduce over a codebase's files into a structured course with modules, lessons, and a quiz. It is a Flowmatic pattern demo, not a port of a published product.

The sample files in `sample-code/` are tiny stand-ins for Flowmatic concepts.

```mermaid
flowchart LR
  MapFiles --> ReduceCourse --> done[end]
```

`MapLessonsNode` is a `BatchNode`: one lesson per file. `ReduceCourseNode` writes JSON with `modules` and `quiz`.

## Run

```bash
./gradlew :cookbook:runReverseCourses
```

Set `OPENAI_API_KEY` to call an OpenAI-compatible endpoint. Otherwise the mock LLM runs offline.
