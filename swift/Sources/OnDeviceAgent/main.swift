import FlowmaticExamples

let shared = try await runOnDeviceAgent(prompt: "Summarize Flowmatic on device")
print(shared.string("answer") ?? "")
print(shared.string("status") ?? "")
