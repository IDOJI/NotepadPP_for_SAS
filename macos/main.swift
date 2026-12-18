import AppKit

final class SASAppDelegate: NSObject, NSApplicationDelegate {
    func applicationWillFinishLaunching(_ notification: Notification) {
        let main = NSMenu()
        let app = NSMenu(title: "SAS Editor")
        add(app, "About SAS Editor", #selector(NSApplication.orderFrontStandardAboutPanel(_:)))
        app.addItem(.separator())
        add(app, "Hide SAS Editor", #selector(NSApplication.hide(_:)), "h")
        add(app, "Quit SAS Editor", #selector(NSApplication.terminate(_:)), "q")
        attach(app, to: main)

        let file = NSMenu(title: "File")
        add(file, "New SAS File", #selector(NSDocumentController.newDocument(_:)), "n")
        add(file, "Open…", #selector(NSDocumentController.openDocument(_:)), "o")
        file.addItem(.separator())
        add(file, "Close", #selector(NSWindow.performClose(_:)), "w")
        add(file, "Save…", #selector(NSDocument.save(_:)), "s")
        add(file, "Duplicate", #selector(NSDocument.duplicate(_:)))
        attach(file, to: main)

        let edit = NSMenu(title: "Edit")
        add(edit, "Undo", Selector(("undo:")), "z")
        add(edit, "Redo", Selector(("redo:")), "Z")
        edit.addItem(.separator())
        add(edit, "Cut", #selector(NSText.cut(_:)), "x")
        add(edit, "Copy", #selector(NSText.copy(_:)), "c")
        add(edit, "Paste", #selector(NSText.paste(_:)), "v")
        add(edit, "Select All", #selector(NSText.selectAll(_:)), "a")
        edit.addItem(.separator())
        let find = add(edit, "Find…", #selector(NSTextView.performTextFinderAction(_:)), "f")
        find.tag = NSTextFinder.Action.showFindInterface.rawValue
        add(edit, "Toggle SAS Comment", #selector(EditorController.toggleComment(_:)), "/")
        add(edit, "Format SAS Indentation", #selector(EditorController.formatDocument(_:)))
        let complete = add(edit, "Complete", #selector(NSTextView.complete(_:)), " ")
        complete.keyEquivalentModifierMask = [.control]
        attach(edit, to: main)

        let view = NSMenu(title: "View")
        attach(EditorController.appearanceMenu(), to: view)
        view.addItem(.separator())
        add(view, "Toggle Outline", #selector(EditorController.toggleOutline(_:)), "O")
        add(view, "Filter Outline", #selector(EditorController.filterOutline(_:)), "F")
        add(view, "Expand All", #selector(EditorController.expandAll(_:)))
        add(view, "Collapse All", #selector(EditorController.collapseAll(_:)))
        attach(view, to: main)

        let windows = NSMenu(title: "Window")
        add(windows, "Minimize", #selector(NSWindow.performMiniaturize(_:)), "m")
        add(windows, "Zoom", #selector(NSWindow.performZoom(_:)))
        windows.addItem(.separator())
        add(windows, "Bring All to Front", #selector(NSApplication.arrangeInFront(_:)))
        attach(windows, to: main)
        NSApp.windowsMenu = windows

        let help = NSMenu(title: "Help")
        add(help, "Open SAS Example", #selector(openExample(_:))).target = self
        attach(help, to: main)
        NSApp.helpMenu = help
        NSApp.mainMenu = main
    }

    private func attach(_ menu: NSMenu, to parent: NSMenu) {
        let item = NSMenuItem(title: menu.title, action: nil, keyEquivalent: "")
        item.submenu = menu
        parent.addItem(item)
    }

    @discardableResult
    private func add(_ menu: NSMenu, _ title: String, _ action: Selector, _ shortcut: String = "") -> NSMenuItem {
        menu.addItem(withTitle: title, action: action, keyEquivalent: shortcut)
    }

    @objc private func openExample(_ sender: Any?) {
        guard let url = Bundle.main.url(forResource: "macOS Example", withExtension: "sas") else { return }
        let controller = NSDocumentController.shared
        guard let type = controller.defaultType else { return }
        do {
            let document = try controller.makeUntitledDocument(ofType: type)
            try document.read(from: Data(contentsOf: url), ofType: type)
            controller.addDocument(document)
            document.makeWindowControllers()
            document.showWindows()
        } catch {
            NSApp.presentError(error)
        }
    }
}

private func verifySourceFiles() throws {
    @discardableResult
    func roundTrip(_ bytes: Data, _ expected: String) throws -> SASSourceFile {
        let file = try SASSourceFile(data: bytes)
        precondition(file.text.utf8.elementsEqual(expected.utf8))
        let saved = try file.data(for: file.text)
        precondition(saved == bytes)
        return file
    }

    let unicode = "/* 한글🙂 */\r\n"
    let utf8 = Data(unicode.utf8)
    let newFile = try SASSourceFile().data(for: unicode)
    precondition(newFile == utf8)
    try roundTrip(Data(), "")
    let ascii = try roundTrip(Data("run;\n".utf8), "run;\n")
    let asUTF8 = try ascii.data(for: "/* 한글 */\n")
    precondition(asUTF8 == Data("/* 한글 */\n".utf8))
    try roundTrip(Data([0xC2, 0xA9]), "©") // Also a valid CP949 pair, but UTF-8 takes priority.
    try roundTrip(utf8, unicode)
    try roundTrip(Data([0xEF, 0xBB, 0xBF]) + utf8, unicode)
    try roundTrip(Data([0xFF, 0xFE]) + unicode.data(using: .utf16LittleEndian)!, unicode)
    try roundTrip(Data([0xFE, 0xFF]) + unicode.data(using: .utf16BigEndian)!, unicode)

    let hangul = Data([0xC7, 0xD1, 0xB1, 0xDB]) // 한글 in EUC-KR and CP949
    let bytes = Data("/* # ".utf8) + hangul + Data(" */\r\n".utf8)
    let korean = try roundTrip(bytes, "/* # 한글 */\r\n")
    precondition(Analysis.parse(korean.text).sections.first?.title == "한글")
    let mixed = try roundTrip(bytes + Data("run;\n".utf8), korean.text + "run;\n")
    let mixedEdit = try mixed.data(for: mixed.text + "quit;")
    precondition(mixedEdit == bytes + Data("run;\nquit;".utf8))
    let edited = try korean.data(for: korean.text + "/* 갂 */\n")
    precondition(edited == bytes + Data("/* ".utf8) + Data([0x81, 0x41]) + Data(" */\r\n".utf8))
    try roundTrip(edited, korean.text + "/* 갂 */\r\n")
    do {
        _ = try korean.data(for: korean.text + "🙂")
        preconditionFailure("Unsupported characters must prevent a CP949 save")
    } catch let error as CocoaError where error.code == .fileWriteInapplicableStringEncoding {
        precondition(error.localizedDescription.contains("U+1F642") && error.localizedDescription.contains("line 2"))
    }

    for bad in [Data([0x81]), Data([0x41, 0]), Data([0xEF, 0xBB, 0xBF]) + hangul, Data([0xFF, 0xFE, 0x41])] {
        do {
            _ = try SASSourceFile(data: bad)
            preconditionFailure("Accepted malformed source")
        } catch let error as CocoaError where error.code == .fileReadInapplicableStringEncoding {}
    }
}

func runSelfTest() throws {
    try verifySourceFiles()
    precondition(Theme.all.map(\.id) == ["light", "dark", "dawn", "sand", "forest"])
    guard let fixture = Bundle.main.url(forResource: "macOS Example", withExtension: "sas") else {
        preconditionFailure("Example source is missing")
    }
    let sample = try String(contentsOf: fixture, encoding: .utf8)
    let analysis = Analysis.parse(sample)
    precondition(analysis.sections.first?.title == "SAS Editor")
    precondition(!analysis.structure.isEmpty && !analysis.spans.isEmpty)
    let unicode = "/* # 한글🙂 */\r\nproc sql;\r\nselect left /* comment */ (이름) from DM; quit;\r\n"
    let parsed = Analysis.parse(unicode)
    precondition(parsed.sections.first?.title == "한글🙂")
    let function = parsed.spans.first { $0.role == .function }
    precondition(function.map { (unicode as NSString).substring(with: $0.range) } == "left")
    let sql = "libname TABLE 'example'; proc sql; create TABLE TABLE.out as select a.id from work.TABLE as a; quit;" as NSString
    let sqlSpans = Analysis.parse(sql as String).spans
    precondition(sqlSpans.filter { $0.role == .column }.map { sql.substring(with: $0.range) }.joined() == "a.id")
    precondition(sqlSpans.filter { $0.role == .dataset }.map { sql.substring(with: $0.range) }.joined() == "TABLE.outwork.TABLE")
    let tableKeywords = sqlSpans.filter {
        $0.role == .keyword && sql.substring(with: $0.range) == "TABLE"
    }
    precondition(tableKeywords.map(\.range.location) == [sql.range(of: "TABLE TABLE.out").location])
    let macros = """
        %if NOT &_TFL_PUBLISHED. OR &SYSCC.>4 %then %do;
            %put "한글 &&indirect.. &quoted" '&literal.' /* &comment. */;
            %let ordinary = &undotted;
        %end;
        """ as NSString
    let macroReferences = Analysis.parse(macros as String).spans.filter { $0.role == .macroReference }
    precondition(macroReferences.map { macros.substring(with: $0.range) } ==
                 ["&_TFL_PUBLISHED.", "&SYSCC.", "&&indirect.", "&quoted", "&undotted"])
    let headingSource = """
        /* ======== */
        /* # 한글 제목 */
        /* ======== */
        /* ## Child */
        /* Ordinary note with # */
        title "/* ## Quoted text */";
        """ as NSString
    let headings = Analysis.parse(headingSource as String)
    precondition(headings.sections.first?.children.count == 1)
    precondition(headings.spans.filter { $0.role == .sectionHeading }.map {
        headingSource.substring(with: $0.range)
    } == ["/* # 한글 제목 */", "/* ## Child */"])
    print("SAS Editor verified file encodings, five bundled themes, outline hierarchy, contextual syntax and Unicode offsets.")
}

if CommandLine.arguments.contains("--self-test") {
    try runSelfTest()
} else {
    let application = NSApplication.shared
    let delegate = SASAppDelegate()
    application.delegate = delegate
    application.setActivationPolicy(.regular)
    application.run()
}
