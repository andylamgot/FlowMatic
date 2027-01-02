import FlowmaticExamples

let failed = try await runJsonWorkflow(forceFail: true)
print(failed.string("answer") ?? "")
let ok = try await runJsonWorkflow(forceFail: false)
print(ok.string("answer") ?? "")
