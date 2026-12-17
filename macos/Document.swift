import AppKit

@objc(SASDocument)
final class SASDocument: NSDocument {
    private var file = SASSourceFile()
    private var workspace: EditorController? { windowControllers.first as? EditorController }

    override class var autosavesInPlace: Bool { true }

    override func makeWindowControllers() {
        let controller = EditorController(document: self, source: file.text)
        addWindowController(controller)
        controller.window?.setFrameAutosaveName("SAS Editor")
    }

    override func read(from data: Data, ofType typeName: String) throws {
        file = try SASSourceFile(data: data)
        workspace?.load(file.text)
    }

    override func data(ofType typeName: String) throws -> Data {
        try file.data(for: workspace?.source ?? file.text)
    }
}
