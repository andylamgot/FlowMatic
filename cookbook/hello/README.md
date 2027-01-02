# Hello flow

Built with Flowmatic: real product patterns.

A single Flowmatic node writes a message into the shared store.

This is the smallest runnable graph in the cookbook. The same pattern also lives in [`examples/Hello.kt`](../../examples/src/jvmMain/kotlin/io/flowmatic/examples/Hello.kt).

```mermaid
flowchart LR
  HelloNode --> done[end]
```

## Run

```bash
./gradlew :cookbook:runHello
./gradlew :cookbook:jvmTest
```

Offline by default. No model call.
