import AppKit

@objc(SASDocument)
final class SASDocument: NSDocument {
    private var initialText = ""
    private var encoding = String.Encoding.utf8
    private var byteOrderMark = Data()
    private var workspace: EditorController? { windowControllers.first as? EditorController }

    override class var autosavesInPlace: Bool { true }

    override func makeWindowControllers() {
        let controller = EditorController(document: self, source: initialText)
        addWindowController(controller)
        controller.window?.setFrameAutosaveName("SAS Editor")
    }

    override func read(from data: Data, ofType typeName: String) throws {
        switch Array(data.prefix(3)) {
        case [0xEF, 0xBB, 0xBF]:
            encoding = .utf8
            byteOrderMark = Data([0xEF, 0xBB, 0xBF])
        case let prefix where prefix.starts(with: [0xFF, 0xFE]):
            encoding = .utf16LittleEndian
            byteOrderMark = Data([0xFF, 0xFE])
        case let prefix where prefix.starts(with: [0xFE, 0xFF]):
            encoding = .utf16BigEndian
            byteOrderMark = Data([0xFE, 0xFF])
        default:
            encoding = .utf8
            byteOrderMark = Data()
        }
        let contents = Data(data.dropFirst(byteOrderMark.count))
        guard let source = String(data: contents, encoding: encoding), !source.contains("\0") else {
            throw CocoaError(.fileReadInapplicableStringEncoding)
        }
        initialText = source
        workspace?.load(source)
    }

    override func data(ofType typeName: String) throws -> Data {
        let source = workspace?.source ?? initialText
        guard let data = source.data(using: encoding) else {
            throw CocoaError(.fileWriteInapplicableStringEncoding)
        }
        return byteOrderMark + data
    }
}
