# Flowmatic for Swift

Swift 6 package for iOS, macOS, and Linux. See the [Swift docs](https://andylamgot.github.io/FlowMatic/swift/).

```bash
swift test
swift run Hello
swift run OnDeviceAgent
```

Concurrent tenants should call `flow.run(shared, params:)`. Update one `SharedStore` key from parallel tasks with `withLock`.
