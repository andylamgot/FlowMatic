open class BatchNode: Node, @unchecked Sendable {
    override func execInternal(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let items = asItemList(prepRes)
        var results: [(any Sendable)?] = []
        results.reserveCapacity(items.count)
        for item in items {
            let value = try await Runtime.withFreshRetry {
                try await super.execInternal(item)
            }
            results.append(value)
        }
        return BatchResults(results)
    }
}

open class ParallelBatchNode: Node, @unchecked Sendable {
    override func execInternal(_ prepRes: (any Sendable)?) async throws -> (any Sendable)? {
        let items = asItemList(prepRes)
        return try await withThrowingTaskGroup(of: (Int, BatchSlot).self) { group in
            for (index, item) in items.enumerated() {
                group.addTask {
                    let value = try await Runtime.withFreshRetry {
                        try await self.execInternalItem(item)
                    }
                    return (index, BatchSlot(value))
                }
            }
            var ordered = Array<(any Sendable)?>(repeating: nil, count: items.count)
            for try await (index, slot) in group {
                ordered[index] = slot.value
            }
            return BatchResults(ordered)
        }
    }

    private func execInternalItem(_ item: any Sendable) async throws -> (any Sendable)? {
        try await super.execInternal(item)
    }
}

private struct BatchSlot: Sendable {
    let value: (any Sendable)?

    init(_ value: (any Sendable)?) {
        self.value = value
    }
}
