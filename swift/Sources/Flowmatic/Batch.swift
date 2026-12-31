open class BatchNode: Node, @unchecked Sendable {
    override func execInternal(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let items = asItemList(prepRes)
        var results: [any Sendable] = []
        results.reserveCapacity(items.count)
        for item in items {
            let value = try await Runtime.withFreshRetry {
                try await super.execInternal(item)
            }
            results.append(value ?? OptionalSendable.none)
        }
        return results
    }
}

open class ParallelBatchNode: Node, @unchecked Sendable {
    override func execInternal(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let items = asItemList(prepRes)
        return try await withThrowingTaskGroup(of: (Int, any Sendable).self) { group in
            for (index, item) in items.enumerated() {
                group.addTask {
                    let value = try await Runtime.withFreshRetry {
                        try await self.execInternalItem(item)
                    }
                    return (index, value ?? OptionalSendable.none)
                }
            }
            var ordered = Array<(any Sendable)?>(repeating: nil, count: items.count)
            for try await (index, value) in group {
                ordered[index] = value
            }
            return ordered.map { $0 ?? OptionalSendable.none }
        }
    }

    private func execInternalItem(_ item: any Sendable) async throws -> (any Sendable)? {
        try await super.execInternal(item)
    }
}

enum OptionalSendable: Sendable {
    case none
}
