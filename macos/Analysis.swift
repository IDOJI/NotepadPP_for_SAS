import Foundation

enum SyntaxRole {
    case comment, sectionHeading, keyword, function, string, number, macro, macroReference, dataset, column
}

struct SyntaxSpan {
    let range: NSRange
    let role: SyntaxRole
}

final class Section: NSObject {
    let title: String
    let level: Int
    let line: Int
    let marker: Int
    let range: NSRange
    let index: Int?
    let hashHeading: Bool
    weak var parent: Section?
    var children = [Section]()

    init(title: String, level: Int, line: Int, marker: Int = 0, range: NSRange, index: Int? = nil, hashHeading: Bool = false) {
        self.title = title
        self.level = level
        self.line = line
        self.marker = marker
        self.range = range
        self.index = index
        self.hashHeading = hashHeading
    }
}

struct Analysis {
    var sections = [Section]()
    var structure = [Section]()
    var diagnostics = [Section]()
    var spans = [SyntaxSpan]()
    var macros = [String]()

    private static let macroReference = try! NSRegularExpression(pattern: #"(?<!&)&++[a-zA-Z_][a-zA-Z_0-9]*\.?"#)

    static let keywords = Set("""
        and as by calculated case class connect create data delete distinct do drop else end exists format from
        group having if in infile informat input insert into join keep label left length libname merge not on or
        order otherwise output proc quit rename retain right inner outer full cross select set stop table then to
        union update values when where array attrib cards datalines run sql means print sort freq options ods
        """.split { $0.isWhitespace }.map(String.init))

    static func parse(_ source: String) -> Analysis {
        var result = Analysis()
        let text = source as NSString
        let offsets = UTF8Offsets(source)
        source.withCString { bytes in
            var headingLines = Set<Int32>()
            var outline = SASOutline()
            var options = SASOutlineOptions(section_min_equals: 4, subsection_min_stars: 4)
            if sas_outline_parse_with_options(bytes, offsets.byteCount, &options, &outline) != 0 {
                defer { sas_outline_free(&outline) }
                var nodes = [Section]()
                nodes.reserveCapacity(outline.count)
                for index in 0..<outline.count {
                    let entry = outline.entries[index]
                    let title = String(cString: entry.title)
                    var start = 0
                    var end = 0
                    guard sas_outline_range(bytes, offsets.byteCount, &outline, index, 0, &start, &end) != 0 else { break }
                    if entry.hash_heading != 0 { headingLines.insert(entry.line) }
                    let range = offsets.range(start, end)
                    let display = title.replacingOccurrences(of: "@", with: "").trimmingCharacters(in: .whitespaces)
                    let node = Section(title: display.isEmpty ? title : display, level: Int(entry.level),
                                       line: Int(entry.line), marker: min(5, title.filter { $0 == "@" }.count),
                                       range: range, index: index, hashHeading: entry.hash_heading != 0)
                    if entry.parent_index >= 0 {
                        let parent = nodes[Int(entry.parent_index)]
                        parent.children.append(node)
                        node.parent = parent
                    } else {
                        result.sections.append(node)
                    }
                    nodes.append(node)
                }
            }

            var document = SaDoc()
            guard sa_parse(bytes, offsets.byteCount, &document) != 0 else { return }
            defer { sa_free(&document) }

            for i in 0..<Int(document.nt) {
                let token = document.tokens[i]
                let range = offsets.range(token.start, token.end)
                if token.kind == SA_VAR || (token.kind == SA_STRING && bytes[token.start] == 34) {
                    var start = token.start
                    var end = token.end
                    if token.kind == SA_VAR {
                        // The parser indexes the name and leaves the indirect
                        // prefix and terminating dot as punctuation.
                        while start > 0 && bytes[start - 1] == 38 { start -= 1 }
                        if end < offsets.byteCount && bytes[end] == 46 { end += 1 }
                    } else {
                        result.spans.append(SyntaxSpan(range: range, role: .string))
                    }
                    let slice = offsets.range(start, end)
                    macroReference.enumerateMatches(in: text.substring(with: slice),
                                                    range: NSRange(location: 0, length: slice.length)) { match, _, _ in
                        if let match {
                            let range = NSRange(location: slice.location + match.range.location, length: match.range.length)
                            result.spans.append(SyntaxSpan(range: range, role: .macroReference))
                        }
                    }
                    continue
                }
                if token.reference_style != SA_STYLE_DEFAULT {
                    let role: SyntaxRole = token.reference_style == SA_STYLE_DATASET ? .dataset : .column
                    result.spans.append(SyntaxSpan(range: range, role: role))
                    continue
                }
                let role: SyntaxRole?
                switch token.kind {
                case Int32(SA_COMMENT): role = headingLines.contains(token.line) ? .sectionHeading : .comment
                case Int32(SA_STRING): role = .string
                case Int32(SA_MACWORD): role = .macro
                case Int32(SA_WORD):
                    let name = text.substring(with: range).lowercased()
                    let contextual = sa_contextual_style(&document, Int32(i))
                    let qualified = token.start > 0 && bytes[token.start - 1] == 46
                    if contextual == SA_STYLE_IDENTIFIER { role = nil }
                    else if contextual == SA_STYLE_FUNCTION { role = .function }
                    else if contextual == SA_STYLE_STATEMENT || (!qualified && keywords.contains(name)) { role = .keyword }
                    else if let first = name.utf8.first, (48...57).contains(first) { role = .number }
                    else if !qualified, i + 1 < Int(document.nt),
                            document.tokens[i + 1].kind == SA_PUNCT, bytes[document.tokens[i + 1].start] == 40 {
                        role = .function
                    } else { role = nil }
                default: role = nil
                }
                if let role { result.spans.append(SyntaxSpan(range: range, role: role)) }
            }
            var blocks = [Int32: Section]()
            for i in 0..<Int(document.nb) {
                var block = document.blocks[i]
                guard block.kind != SA_PAREN else { continue }
                let token = document.tokens[Int(block.open)]
                let range = offsets.range(token.start, token.end)
                let word = text.substring(with: range).uppercased()
                let name = stringFromTuple(&block.name)
                var parent = block.parent
                while parent >= 0 && blocks[parent] == nil { parent = document.blocks[Int(parent)].parent }
                let node = Section(title: name.isEmpty ? word : "\(word) \(name)", level: (blocks[parent]?.level ?? 0) + 1,
                                   line: Int(token.line), range: range)
                if let ancestor = blocks[parent] {
                    ancestor.children.append(node)
                    node.parent = ancestor
                } else {
                    result.structure.append(node)
                }
                blocks[Int32(i)] = node
            }
            for i in 0..<Int(document.nd) {
                var issue = document.diagnostics[i]
                let token = document.tokens[Int(issue.token)]
                result.diagnostics.append(Section(title: stringFromTuple(&issue.message), level: 1,
                                                  line: Int(token.line), range: offsets.range(token.start, token.end)))
            }
            for i in 0..<Int(document.nm) {
                let name = withUnsafeBytes(of: &document.macros[i].name) {
                    String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self)
                }
                result.macros.append("%" + name)
            }
        }
        return result
    }

    private static func stringFromTuple<T>(_ value: inout T) -> String {
        withUnsafeBytes(of: &value) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
    }
}

private struct UTF8Offsets {
    let byteCount: Int
    private let positions: [Int32]?

    init(_ source: String) {
        byteCount = source.utf8.count
        guard byteCount != source.utf16.count else {
            positions = nil
            return
        }
        var values = [Int32]()
        values.reserveCapacity(byteCount + 1)
        var utf16: Int32 = 0
        for scalar in source.unicodeScalars {
            let width = scalar.utf8.count
            for _ in 0..<width { values.append(utf16) }
            utf16 += scalar.value > 0xFFFF ? 2 : 1
        }
        values.append(utf16)
        positions = values
    }

    func range(_ start: Int, _ end: Int) -> NSRange {
        guard let positions else { return NSRange(location: start, length: end - start) }
        return NSRange(location: Int(positions[start]), length: Int(positions[end] - positions[start]))
    }
}
