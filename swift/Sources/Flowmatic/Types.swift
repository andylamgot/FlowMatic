import Foundation

final class Mutex<Value>: @unchecked Sendable {
    private let lock = NSLock()
    private var value: Value

    init(_ initialValue: Value) {
        self.value = initialValue
    }

    func withLock<Result>(_ body: (inout Value) throws -> Result) rethrows -> Result {
        lock.lock()
        defer { lock.unlock() }
        return try body(&value)
    }
}

public protocol BatchItems: Sendable {
    var batchItems: [any Sendable] { get }
}

public struct BatchList: BatchItems {
    public let batchItems: [any Sendable]

    public init(_ items: [any Sendable]) {
        self.batchItems = items
    }

    public init<T: Sendable>(_ items: [T]) {
        self.batchItems = items.map { $0 as any Sendable }
    }
}

public struct BatchResults: Sendable {
    public let values: [(any Sendable)?]

    public init(_ values: [(any Sendable)?]) {
        self.values = values
    }

    public var count: Int { values.count }

    public func compactMap<T>(_ transform: (any Sendable) -> T?) -> [T] {
        values.compactMap { value in
            guard let value else { return nil }
            return transform(value)
        }
    }
}

public final class Params: Sendable {
    private let storage: Mutex<[String: any Sendable]>

    public init(_ values: [String: any Sendable] = [:]) {
        self.storage = Mutex(values)
    }

    public subscript(key: String) -> (any Sendable)? {
        get { storage.withLock { $0[key] } }
        set {
            _ = storage.withLock { values in
                if let newValue {
                    values[key] = newValue
                } else {
                    values.removeValue(forKey: key)
                }
            }
        }
    }

    public var isEmpty: Bool {
        storage.withLock { $0.isEmpty }
    }

    public func snapshot() -> [String: any Sendable] {
        storage.withLock { $0 }
    }

    public func copy() -> Params {
        Params(snapshot())
    }

    public func merging(_ other: Params) -> Params {
        var values = snapshot()
        for (key, value) in other.snapshot() {
            values[key] = value
        }
        return Params(values)
    }
}

extension Params: ExpressibleByDictionaryLiteral {
    public convenience init(dictionaryLiteral elements: (String, any Sendable)...) {
        var values: [String: any Sendable] = [:]
        for (key, value) in elements {
            values[key] = value
        }
        self.init(values)
    }
}

public final class SharedStore: Sendable {
    private let storage: Mutex<[String: any Sendable]>

    public init(_ values: [String: any Sendable] = [:]) {
        self.storage = Mutex(values)
    }

    public subscript(key: String) -> (any Sendable)? {
        get { storage.withLock { $0[key] } }
        set {
            _ = storage.withLock { values in
                if let newValue {
                    values[key] = newValue
                } else {
                    values.removeValue(forKey: key)
                }
            }
        }
    }

    public func snapshot() -> [String: any Sendable] {
        storage.withLock { $0 }
    }

    public func withLock<T: Sendable>(
        _ body: (inout [String: any Sendable]) throws -> T
    ) rethrows -> T {
        try storage.withLock { values in
            try body(&values)
        }
    }

    public func int(_ key: String) -> Int? {
        self[key] as? Int
    }

    public func string(_ key: String) -> String? {
        self[key] as? String
    }

    public func bool(_ key: String) -> Bool? {
        self[key] as? Bool
    }
}

func asItemList(_ prepRes: (any Sendable)?) -> [any Sendable] {
    guard let prepRes else { return [] }
    if let items = prepRes as? any BatchItems {
        return items.batchItems
    }
    if let items = prepRes as? [String] {
        return items.map { $0 as any Sendable }
    }
    if let items = prepRes as? [Int] {
        return items.map { $0 as any Sendable }
    }
    if let items = prepRes as? [Params] {
        return items.map { $0 as any Sendable }
    }
    if let items = prepRes as? [[Int]] {
        return items.map { $0 as any Sendable }
    }
    if let items = prepRes as? [any Sendable] {
        return items
    }
    if let items = prepRes as? Set<String> {
        return items.map { $0 as any Sendable }
    }
    if let items = prepRes as? Set<Int> {
        return items.map { $0 as any Sendable }
    }
    return [prepRes]
}

func asParamBatches(_ prepRes: (any Sendable)?) throws -> [Params] {
    guard let prepRes else { return [] }
    let items = asItemList(prepRes)
    return try items.map { item in
        if let params = item as? Params {
            return params.copy()
        }
        if let dict = item as? [String: any Sendable] {
            return Params(dict)
        }
        if let dict = item as? [String: String] {
            var values: [String: any Sendable] = [:]
            for (key, value) in dict { values[key] = value }
            return Params(values)
        }
        if let dict = item as? [String: Int] {
            var values: [String: any Sendable] = [:]
            for (key, value) in dict { values[key] = value }
            return Params(values)
        }
        throw FlowConfigurationError(
            "BatchFlow prep must return a list of param maps, got \(String(describing: type(of: item)))"
        )
    }
}
