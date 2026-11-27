import AppKit

struct Theme: Decodable {
    let id: String
    let name: String
    let dark: Bool
    let editor, sidebar, text, muted, border, accent, selection, line: String
    let comment, keyword, function, string, number, macro: String

    static let all: [Theme] = {
        guard let url = Bundle.main.url(forResource: "SASThemes", withExtension: "json") else {
            preconditionFailure("SASThemes.json is missing")
        }
        do {
            return try JSONDecoder().decode([Theme].self, from: Data(contentsOf: url))
        } catch {
            preconditionFailure("SASThemes.json: \(error)")
        }
    }()

    static var current: Theme {
        all.first { $0.id == UserDefaults.standard.string(forKey: "editorTheme") } ?? all[1]
    }

    func color(_ key: KeyPath<Theme, String>) -> NSColor {
        Self.color(self[keyPath: key])
    }

    static func color(_ hex: String) -> NSColor {
        let value = UInt32(hex, radix: 16) ?? 0
        return NSColor(srgbRed: CGFloat(value >> 16) / 255,
                       green: CGFloat((value >> 8) & 255) / 255,
                       blue: CGFloat(value & 255) / 255, alpha: 1)
    }
}
