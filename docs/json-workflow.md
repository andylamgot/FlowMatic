# JSON workflow schema

`WorkflowCompiler` turns a JSON definition into a runnable `AsyncFlow` without recompiling Kotlin.

## Definition

```json
{
  "start_node_id": "primary_cloud_ai",
  "nodes": [
    {"id": "primary_cloud_ai", "type": "CloudLLM", "model": "gpt-4o"},
    {"id": "local_backup_ai", "type": "LocalLLM"}
  ],
  "edges": [
    {"source": "primary_cloud_ai", "action": "SUCCESS", "target": null},
    {"source": "primary_cloud_ai", "action": "FAIL", "target": "local_backup_ai"},
    {"source": "local_backup_ai", "action": "SUCCESS", "target": null}
  ],
  "timeout_ms": 30000,
  "max_steps": 1000
}
```

| Field | Required | Meaning |
| --- | --- | --- |
| `start_node_id` | yes | Id of the first node |
| `nodes` | yes | Non-empty list of node objects |
| `nodes[].id` | yes | Unique node id |
| `nodes[].type` | yes | Registry key |
| extra node fields | no | Passed to the factory, for example `model` |
| `edges` | no | Action transitions |
| `edges[].source` | yes | Existing node id |
| `edges[].action` | no | Defaults to `"default"` |
| `edges[].target` | no | Target node id, or `null` to end the run |
| `timeout_ms` | no | Overrides the default run timeout |
| `max_steps` | no | Overrides the default step cap |

## Registry

```kotlin
val registry = NodeRegistry()
    .register("CloudLLM") { spec -> CloudLlm(spec["model"]?.jsonPrimitive?.content ?: "gpt-4o") }
    .register("LocalLLM") { LocalLlm() }

val compiled = WorkflowCompiler(registry).compile(definitionJson)
compiled.flow.runAsync(shared)
```

## Validation errors

Compilation throws `WorkflowCompileException` when:

- `start_node_id` is missing or does not match a node
- a node id is duplicated or a node is missing `id` / `type`
- a node type is not registered
- an edge source or non-null target does not match a node

A `null` target is valid: that action ends the run.
