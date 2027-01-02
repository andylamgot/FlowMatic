# Flowmatic examples

These Kotlin examples compile and run in CI. Product-pattern flows live in the [cookbook](../cookbook/).

| Example | What it shows |
| --- | --- |
| `Hello.kt` | A single node inside a `Flow` |
| `Branching.kt` | Action-based edges and a retry loop |
| `BatchMapReduce.kt` | `BatchNode` map step plus a reduce node |
| `JsonWorkflow.kt` | Runtime JSON compiler with cloud/local fallback |

Run the hello example:

```bash
./gradlew :examples:runHello
```

Run every example test:

```bash
./gradlew :examples:jvmTest
```
