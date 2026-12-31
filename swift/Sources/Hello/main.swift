import FlowmaticExamples

let shared = try await runHello()
print(shared.string("message") ?? "")
