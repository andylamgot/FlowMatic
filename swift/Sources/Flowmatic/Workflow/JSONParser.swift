import Foundation

enum CompilerJSON: Equatable {
    case null
    case bool(Bool)
    case number(String)
    case string(String)
    case array([CompilerJSON])
    case object([String: CompilerJSON])

    func toJSONValue() -> JSONValue {
        switch self {
        case .null:
            return .null
        case .bool(let value):
            return .bool(value)
        case .number(let literal):
            if !literal.contains(where: { $0 == "." || $0 == "e" || $0 == "E" }),
               let integer = Int(literal) {
                return .int(integer)
            }
            if let number = Double(literal) {
                return .double(number)
            }
            return .string(literal)
        case .string(let value):
            return .string(value)
        case .array(let values):
            return .array(values.map { $0.toJSONValue() })
        case .object(let values):
            return .object(values.mapValues { $0.toJSONValue() })
        }
    }
}

func parseCompilerJSON(_ data: Data) throws -> CompilerJSON {
    guard let text = String(data: data, encoding: .utf8) else {
        throw WorkflowCompileError("Workflow JSON is invalid: not UTF-8")
    }
    var parser = JSONParser(text)
    let value = try parser.parseValue()
    parser.skipWhitespace()
    guard parser.isAtEnd else {
        throw WorkflowCompileError("Workflow JSON is invalid: unexpected trailing input")
    }
    return value
}

func parseKotlinLongLiteral(_ raw: String) -> Int64? {
    let text = raw.trimmingCharacters(in: CharacterSet(charactersIn: " \t\n\r"))
    guard !text.isEmpty else { return nil }

    var index = text.startIndex
    var negative = false
    if text[index] == "-" {
        negative = true
        index = text.index(after: index)
        guard index < text.endIndex else { return nil }
    }

    var digits = ""
    while index < text.endIndex, isASCIIDigit(text[index]) {
        digits.append(text[index])
        index = text.index(after: index)
    }
    guard !digits.isEmpty else { return nil }

    var exponent: Int?
    if index < text.endIndex, text[index] == "e" || text[index] == "E" {
        index = text.index(after: index)
        var exponentNegative = false
        if index < text.endIndex, text[index] == "+" || text[index] == "-" {
            exponentNegative = text[index] == "-"
            index = text.index(after: index)
        }
        var exponentDigits = ""
        while index < text.endIndex, isASCIIDigit(text[index]) {
            exponentDigits.append(text[index])
            index = text.index(after: index)
        }
        guard !exponentDigits.isEmpty, let parsed = Int(exponentDigits) else { return nil }
        exponent = exponentNegative ? -parsed : parsed
    }

    guard index == text.endIndex else { return nil }

    if let exponent {
        let signedDigits = negative ? "-\(digits)" : digits
        guard let mantissa = Double(signedDigits) else { return nil }
        let value = mantissa * pow(10.0, Double(exponent))
        guard value.isFinite, floor(value) == value else { return nil }
        if value == Double(Int64.min) {
            return Int64.min
        }
        guard value > Double(Int64.min), value < Double(Int64.max) else { return nil }
        return Int64(value)
    }

    let signed = negative ? "-\(digits)" : digits
    return Int64(signed)
}

func parseKotlinIntLiteral(_ raw: String) -> Int? {
    guard let value = parseKotlinLongLiteral(raw) else { return nil }
    guard value >= Int64(Int32.min), value <= Int64(Int32.max) else { return nil }
    return Int(value)
}

private struct JSONParser {
    private let characters: [Character]
    private var index: Int = 0

    init(_ text: String) {
        self.characters = Array(text)
    }

    var isAtEnd: Bool { index >= characters.count }

    mutating func skipWhitespace() {
        while index < characters.count {
            switch characters[index] {
            case " ", "\t", "\n", "\r":
                index += 1
            default:
                return
            }
        }
    }

    mutating func parseValue() throws -> CompilerJSON {
        skipWhitespace()
        guard index < characters.count else {
            throw WorkflowCompileError("Workflow JSON is invalid: unexpected end of input")
        }
        switch characters[index] {
        case "{":
            return try parseObject()
        case "[":
            return try parseArray()
        case "\"":
            return .string(try parseString())
        case "t":
            try consumeLiteral("true")
            return .bool(true)
        case "f":
            try consumeLiteral("false")
            return .bool(false)
        case "n":
            try consumeLiteral("null")
            return .null
        case "-", "0"..."9":
            return .number(try parseNumber())
        default:
            throw WorkflowCompileError("Workflow JSON is invalid: unexpected character")
        }
    }

    private mutating func parseObject() throws -> CompilerJSON {
        try consume("{")
        skipWhitespace()
        var object: [String: CompilerJSON] = [:]
        if peek("}") {
            index += 1
            return .object(object)
        }
        while true {
            skipWhitespace()
            let key = try parseString()
            skipWhitespace()
            try consume(":")
            let value = try parseValue()
            object[key] = value
            skipWhitespace()
            if peek("}") {
                index += 1
                return .object(object)
            }
            try consume(",")
        }
    }

    private mutating func parseArray() throws -> CompilerJSON {
        try consume("[")
        skipWhitespace()
        var array: [CompilerJSON] = []
        if peek("]") {
            index += 1
            return .array(array)
        }
        while true {
            array.append(try parseValue())
            skipWhitespace()
            if peek("]") {
                index += 1
                return .array(array)
            }
            try consume(",")
        }
    }

    private mutating func parseString() throws -> String {
        try consume("\"")
        var result = ""
        while index < characters.count {
            let character = characters[index]
            index += 1
            if character == "\"" {
                return result
            }
            if character == "\\" {
                guard index < characters.count else {
                    throw WorkflowCompileError("Workflow JSON is invalid: unterminated escape")
                }
                let escaped = characters[index]
                index += 1
                switch escaped {
                case "\"", "\\", "/":
                    result.append(escaped)
                case "b":
                    result.append("\u{08}")
                case "f":
                    result.append("\u{0C}")
                case "n":
                    result.append("\n")
                case "r":
                    result.append("\r")
                case "t":
                    result.append("\t")
                case "u":
                    result.append(try parseUnicodeEscape())
                default:
                    throw WorkflowCompileError("Workflow JSON is invalid: invalid escape")
                }
                continue
            }
            if character.unicodeScalars.contains(where: { $0.value < 0x20 }) {
                throw WorkflowCompileError("Workflow JSON is invalid: unescaped control character")
            }
            result.append(character)
        }
        throw WorkflowCompileError("Workflow JSON is invalid: unterminated string")
    }

    private mutating func parseUnicodeEscape() throws -> Character {
        guard index + 4 <= characters.count else {
            throw WorkflowCompileError("Workflow JSON is invalid: invalid unicode escape")
        }
        let hex = String(characters[index..<(index + 4)])
        index += 4
        guard let value = UInt32(hex, radix: 16), let scalar = UnicodeScalar(value) else {
            throw WorkflowCompileError("Workflow JSON is invalid: invalid unicode escape")
        }
        return Character(scalar)
    }

    private mutating func parseNumber() throws -> String {
        let start = index
        if peek("-") {
            index += 1
        }
        guard index < characters.count, isASCIIDigit(characters[index]) else {
            throw WorkflowCompileError("Workflow JSON is invalid: invalid number")
        }
        if characters[index] == "0" {
            index += 1
            if index < characters.count, isASCIIDigit(characters[index]) {
                throw WorkflowCompileError("Workflow JSON is invalid: invalid number")
            }
        } else {
            while index < characters.count, isASCIIDigit(characters[index]) {
                index += 1
            }
        }
        if peek(".") {
            index += 1
            guard index < characters.count, isASCIIDigit(characters[index]) else {
                throw WorkflowCompileError("Workflow JSON is invalid: invalid number")
            }
            while index < characters.count, isASCIIDigit(characters[index]) {
                index += 1
            }
        }
        if index < characters.count, characters[index] == "e" || characters[index] == "E" {
            index += 1
            if index < characters.count, characters[index] == "+" || characters[index] == "-" {
                index += 1
            }
            guard index < characters.count, isASCIIDigit(characters[index]) else {
                throw WorkflowCompileError("Workflow JSON is invalid: invalid number")
            }
            while index < characters.count, isASCIIDigit(characters[index]) {
                index += 1
            }
        }
        return String(characters[start..<index])
    }

    private mutating func consumeLiteral(_ literal: String) throws {
        for character in literal {
            try consume(character)
        }
    }

    private mutating func consume(_ expected: Character) throws {
        guard index < characters.count, characters[index] == expected else {
            throw WorkflowCompileError("Workflow JSON is invalid: expected '\(expected)'")
        }
        index += 1
    }

    private func peek(_ expected: Character) -> Bool {
        index < characters.count && characters[index] == expected
    }
}

private func isASCIIDigit(_ character: Character) -> Bool {
    character >= "0" && character <= "9"
}
