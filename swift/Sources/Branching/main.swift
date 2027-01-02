import FlowmaticExamples

let shared = try await runBranching(initialScore: 40)
print("result=\(shared.string("result") ?? "") score=\(shared.int("score") ?? 0) attempts=\(shared.int("attempts") ?? 0)")
