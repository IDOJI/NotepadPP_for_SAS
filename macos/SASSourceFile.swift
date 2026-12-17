import CoreFoundation
import Foundation

struct SASSourceFile {
    private static let cp949 = String.Encoding(rawValue: CFStringConvertEncodingToNSStringEncoding(
        CFStringEncoding(CFStringEncodings.dosKorean.rawValue)))
    private static let signatures: [(mark: Data, encoding: String.Encoding)] = [
        (Data([0xEF, 0xBB, 0xBF]), .utf8),
        (Data([0xFF, 0xFE]), .utf16LittleEndian),
        (Data([0xFE, 0xFF]), .utf16BigEndian)
    ]

    private var encoding = String.Encoding.utf8
    private var byteOrderMark = Data()
    private var lineEnding: String?
    private(set) var text = ""

    init() {}

    init(data: Data) throws {
        let decoded: String?
        if let signature = Self.signatures.first(where: { data.starts(with: $0.mark) }) {
            // A BOM is authoritative, even if the following bytes are malformed.
            byteOrderMark = signature.mark
            encoding = signature.encoding
            decoded = String(data: data.dropFirst(byteOrderMark.count), encoding: encoding)
        } else if let utf8 = String(data: data, encoding: .utf8) {
            decoded = utf8
        } else {
            encoding = Self.cp949
            decoded = String(data: data, encoding: encoding)
        }

        // Reject substitutions and incomplete UTF-16 code units before replacing a document.
        guard let decoded, !decoded.utf8.contains(0),
              encoding == .utf8 || decoded.data(using: encoding) == data.dropFirst(byteOrderMark.count) else {
            throw CocoaError(.fileReadInapplicableStringEncoding, userInfo: [
                NSLocalizedRecoverySuggestionErrorKey: "Check that the file is UTF-8, UTF-16 with a byte-order mark, or Korean (CP949/EUC-KR)."
            ])
        }
        text = decoded
        // Swift treats CRLF as one Character. Leave files with mixed line endings alone.
        if let first = decoded.first(where: Self.isLineBreak),
           !decoded.contains(where: { $0 != first && Self.isLineBreak($0) }) {
            lineEnding = String(first)
        }
    }

    private static func isLineBreak(_ character: Character) -> Bool {
        character == "\n" || character == "\r\n" || character == "\r"
    }

    func data(for source: String) throws -> Data {
        var output = source
        if let lineEnding, source != text {
            // Return inserts LF in NSTextView, including in Windows documents.
            output = source.replacingOccurrences(of: #"\r\n?|\n"#, with: lineEnding, options: .regularExpression)
        }
        guard !output.utf8.contains(0),
              let bytes = output.data(using: encoding, allowLossyConversion: false),
              encoding != Self.cp949 || String(data: bytes, encoding: encoding) == output else {
            throw writeError(in: output)
        }
        return byteOrderMark + bytes
    }

    private func writeError(in source: String) -> CocoaError {
        let name = encoding == Self.cp949 ? "Korean (CP949)" : String.localizedName(of: encoding)
        var line = 1
        let invalid = source.first { character in
            if Self.isLineBreak(character) {
                line += 1
                return false
            }
            if character.isASCII { return character == "\0" }
            let string = String(character)
            guard let bytes = string.data(using: encoding, allowLossyConversion: false) else { return true }
            return String(data: bytes, encoding: encoding) != string
        }
        var reason = "Some text cannot be saved in \(name)."
        if let invalid {
            let codes = invalid.unicodeScalars.map { String(format: "U+%04X", $0.value) }.joined(separator: " ")
            reason = "The character “\(invalid)” (\(codes)) on line \(line) cannot be saved in \(name)."
        }
        return CocoaError(.fileWriteInapplicableStringEncoding, userInfo: [
            NSLocalizedDescriptionKey: reason,
            NSLocalizedRecoverySuggestionErrorKey: "Replace the unsupported character and save again. The file on disk is unchanged."
        ])
    }
}
