import AppKit

final class EditorController: NSWindowController, NSTextViewDelegate, NSSearchFieldDelegate,
                              NSOutlineViewDataSource, NSOutlineViewDelegate, NSToolbarDelegate {
    static let themeChanged = Notification.Name("SASThemeChanged")
    private enum Navigator: Int { case outline, structure, diagnostics }
    private let editor = CodeView(frame: .zero)
    private let outline = NSOutlineView()
    private let sidebar = NSView()
    private let bottom = NSView()
    private let search = NSSearchField()
    private let summary = NSTextField(labelWithString: "")
    private let location = NSTextField(labelWithString: "")
    private let empty = NSTextField(wrappingLabelWithString: "")
    private let navigator = NSSegmentedControl(labels: ["Outline", "Structure", "Diagnostics"],
                                                trackingMode: .selectOne, target: nil, action: nil)
    private let editorScroll = NSScrollView()
    private let outlineScroll = NSScrollView()
    private lazy var gutter = LineNumbers(scrollView: editorScroll, orientation: .verticalRuler)
    private let font = NSFont.monospacedSystemFont(ofSize: 13, weight: .regular)
    private let backgroundQueue = DispatchQueue(label: "SAS analysis", qos: .userInitiated)
    private let split = NSSplitViewController()
    private var pending: DispatchWorkItem?
    private var revision = 0
    private var analysisRevision = -1
    private var analysis = Analysis()
    private var theme = Theme.current
    private var roots = [Section]()
    private var visibleChildren = [ObjectIdentifier: [Section]]()
    private var collapsed = Set<String>()
    private let dragType = NSPasteboard.PasteboardType("com.idoji.sas-outline-section")
    private var draggedSection: Section?
    private var currentSection: Section?
    private var updatingOutline = false
    private var mode: Navigator { Navigator(rawValue: navigator.selectedSegment) ?? .outline }
    private weak var sasDocument: SASDocument?
    var source: String { editor.string }

    init(document: SASDocument, source: String) {
        sasDocument = document
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1080, height: 710),
                              styleMask: [.titled, .closable, .resizable, .miniaturizable],
                              backing: .buffered, defer: true)
        super.init(window: window)
        window.minSize = NSSize(width: 680, height: 420)
        window.tabbingMode = .preferred
        window.tabbingIdentifier = "SAS Editor"
        window.title = document.displayName
        window.toolbarStyle = .unified
        configureEditor()
        configureSidebar()
        configureWorkspace()
        let toolbar = NSToolbar(identifier: "SAS Workspace")
        toolbar.delegate = self
        toolbar.displayMode = .iconOnly
        window.toolbar = toolbar
        window.setContentSize(NSSize(width: 1080, height: 710))
        window.contentView?.layoutSubtreeIfNeeded()
        split.splitView.setPosition(270, ofDividerAt: 0)
        window.center()
        window.initialFirstResponder = editor
        NotificationCenter.default.addObserver(self, selector: #selector(applyTheme),
                                               name: Self.themeChanged, object: nil)
        load(source)
        applyTheme()
    }

    required init?(coder: NSCoder) { fatalError("Use init(document:source:)") }

    private func configureEditor() {
        editor.minSize = .zero
        editor.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        editor.isVerticallyResizable = true
        editor.isHorizontallyResizable = true
        editor.autoresizingMask = [.width]
        editor.textContainer?.containerSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        editor.textContainer?.widthTracksTextView = false
        editor.textContainerInset = NSSize(width: 13, height: 14)
        editor.textContainer?.lineFragmentPadding = 0
        editor.isRichText = false
        editor.importsGraphics = false
        editor.isAutomaticQuoteSubstitutionEnabled = false
        editor.isAutomaticDashSubstitutionEnabled = false
        editor.isAutomaticTextReplacementEnabled = false
        editor.isContinuousSpellCheckingEnabled = false
        editor.isAutomaticSpellingCorrectionEnabled = false
        editor.isAutomaticLinkDetectionEnabled = false
        editor.allowsUndo = true
        editor.usesFindBar = true
        editor.delegate = self
        editor.setAccessibilityLabel("SAS source editor")
        editorScroll.hasVerticalScroller = true
        editorScroll.hasHorizontalScroller = true
        editorScroll.documentView = editor
        editorScroll.verticalRulerView = gutter
        editorScroll.hasVerticalRuler = true
        editorScroll.rulersVisible = true
        gutter.ruleThickness = 51
        gutter.clientView = editor
        editorScroll.contentView.postsBoundsChangedNotifications = true
        NotificationCenter.default.addObserver(self, selector: #selector(redrawGutter),
                                               name: NSView.boundsDidChangeNotification, object: editorScroll.contentView)
    }

    private func configureSidebar() {
        navigator.selectedSegment = 0
        navigator.segmentStyle = .rounded
        navigator.target = self
        navigator.action = #selector(changeNavigator)
        for (segment, width) in [68.0, 77.0, 91.0].enumerated() {
            navigator.setWidth(width, forSegment: segment)
        }
        search.placeholderString = "Filter outline"
        search.sendsSearchStringImmediately = true
        search.delegate = self
        search.setAccessibilityLabel("Filter navigator")
        outline.headerView = nil
        outline.style = .sourceList
        outline.rowHeight = 26
        outline.indentationPerLevel = 13
        outline.indentationMarkerFollowsCell = true
        outline.selectionHighlightStyle = .regular
        outline.delegate = self
        outline.dataSource = self
        outline.target = self
        outline.doubleAction = #selector(focusEditor)
        outline.registerForDraggedTypes([dragType])
        outline.setDraggingSourceOperationMask(.move, forLocal: true)
        let menu = NSMenu()
        let copy = menu.addItem(withTitle: "Copy Section Code", action: #selector(copySection(_:)), keyEquivalent: "")
        copy.target = self
        outline.menu = menu
        outline.setAccessibilityLabel("SAS navigator")
        let column = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("Title"))
        column.resizingMask = .autoresizingMask
        outline.addTableColumn(column)
        outline.outlineTableColumn = column
        outlineScroll.documentView = outline
        outlineScroll.hasVerticalScroller = true
        outlineScroll.drawsBackground = false
        empty.alignment = .center
        empty.maximumNumberOfLines = 3
        empty.font = .systemFont(ofSize: 12)
        [navigator, search, outlineScroll, empty].forEach {
            $0.translatesAutoresizingMaskIntoConstraints = false
            sidebar.addSubview($0)
        }
        NSLayoutConstraint.activate([
            navigator.topAnchor.constraint(equalTo: sidebar.topAnchor, constant: 15),
            navigator.centerXAnchor.constraint(equalTo: sidebar.centerXAnchor),
            search.topAnchor.constraint(equalTo: navigator.bottomAnchor, constant: 11),
            search.leadingAnchor.constraint(equalTo: sidebar.leadingAnchor, constant: 13),
            search.trailingAnchor.constraint(equalTo: sidebar.trailingAnchor, constant: -13),
            outlineScroll.topAnchor.constraint(equalTo: search.bottomAnchor, constant: 10),
            outlineScroll.leadingAnchor.constraint(equalTo: sidebar.leadingAnchor, constant: 5),
            outlineScroll.trailingAnchor.constraint(equalTo: sidebar.trailingAnchor, constant: -5),
            outlineScroll.bottomAnchor.constraint(equalTo: sidebar.bottomAnchor, constant: -8),
            empty.topAnchor.constraint(equalTo: outlineScroll.topAnchor, constant: 24),
            empty.leadingAnchor.constraint(equalTo: sidebar.leadingAnchor, constant: 20),
            empty.trailingAnchor.constraint(equalTo: sidebar.trailingAnchor, constant: -20)
        ])
    }

    private func configureWorkspace() {
        let left = NSViewController()
        left.view = sidebar
        let right = NSViewController()
        right.view = NSView()
        right.view.addSubview(editorScroll)
        right.view.addSubview(bottom)
        bottom.addSubview(summary)
        bottom.addSubview(location)
        summary.font = .systemFont(ofSize: 11, weight: .medium)
        location.font = .monospacedDigitSystemFont(ofSize: 11, weight: .medium)
        [editorScroll, bottom, summary, location].forEach { $0.translatesAutoresizingMaskIntoConstraints = false }
        NSLayoutConstraint.activate([
            editorScroll.topAnchor.constraint(equalTo: right.view.topAnchor),
            editorScroll.leadingAnchor.constraint(equalTo: right.view.leadingAnchor),
            editorScroll.trailingAnchor.constraint(equalTo: right.view.trailingAnchor),
            editorScroll.bottomAnchor.constraint(equalTo: bottom.topAnchor),
            bottom.leadingAnchor.constraint(equalTo: right.view.leadingAnchor),
            bottom.trailingAnchor.constraint(equalTo: right.view.trailingAnchor),
            bottom.bottomAnchor.constraint(equalTo: right.view.bottomAnchor),
            bottom.heightAnchor.constraint(equalToConstant: 29),
            summary.leadingAnchor.constraint(equalTo: bottom.leadingAnchor, constant: 13),
            summary.centerYAnchor.constraint(equalTo: bottom.centerYAnchor),
            location.trailingAnchor.constraint(equalTo: bottom.trailingAnchor, constant: -14),
            location.centerYAnchor.constraint(equalTo: bottom.centerYAnchor),
            summary.trailingAnchor.constraint(lessThanOrEqualTo: location.leadingAnchor, constant: -12)
        ])
        split.splitView.isVertical = true
        split.splitView.dividerStyle = .thin
        let item = NSSplitViewItem(viewController: left)
        item.minimumThickness = 255
        item.maximumThickness = 440
        item.preferredThicknessFraction = 0.255
        item.canCollapse = true
        split.addSplitViewItem(item)
        split.addSplitViewItem(NSSplitViewItem(viewController: right))
        window?.contentViewController = split
    }

    func load(_ source: String) {
        editor.string = source
        editor.setSelectedRange(NSRange(location: 0, length: 0))
        editor.rebuildLineStarts()
        queueAnalysis()
        updateLocation()
    }

    @objc private func applyTheme() {
        theme = .current
        window?.appearance = NSAppearance(named: theme.dark ? .darkAqua : .aqua)
        for surface in [sidebar, bottom] {
            surface.wantsLayer = true
            surface.layer?.backgroundColor = theme.color(\.sidebar).cgColor
        }
        editor.backgroundColor = theme.color(\.editor)
        editor.activeLineColor = theme.color(\.line)
        editor.insertionPointColor = theme.color(\.accent)
        editor.selectedTextAttributes = [.backgroundColor: theme.color(\.selection), .foregroundColor: theme.color(\.text)]
        outline.backgroundColor = theme.color(\.sidebar)
        for label in [summary, location, empty] { label.textColor = theme.color(\.muted) }
        gutter.theme = theme
        redrawGutter()
        highlight()
        refreshOutline()
    }

    private func queueAnalysis() {
        pending?.cancel()
        revision += 1
        let version = revision
        let snapshot = source
        let work = DispatchWorkItem { [weak self] in
            let output = Analysis.parse(snapshot)
            DispatchQueue.main.async { [weak self] in
                guard let self, revision == version else { return }
                analysis = output
                analysisRevision = version
                highlight()
                refreshOutline()
                summary.stringValue = analysis.diagnostics.isEmpty ? "SAS" : "SAS   ·   \(analysis.diagnostics.count) diagnostics"
            }
        }
        pending = work
        backgroundQueue.asyncAfter(deadline: .now() + .milliseconds(150), execute: work)
    }

    private func highlight() {
        guard let storage = editor.textStorage, let layout = editor.layoutManager else { return }
        let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: theme.color(\.text)]
        let range = NSRange(location: 0, length: storage.length)
        storage.setAttributes(attrs, range: range)
        layout.removeTemporaryAttribute(.foregroundColor, forCharacterRange: range)
        editor.typingAttributes = attrs
        guard analysisRevision == revision else { return }
        let colors: [SyntaxRole: NSColor] = [
            .comment: theme.color(\.comment), .keyword: theme.color(\.keyword), .function: theme.color(\.function),
            .sectionHeading: Theme.color(theme.dark ? "F4A6C8" : "8A2F5B"),
            .string: theme.color(\.string), .number: theme.color(\.number), .macro: theme.color(\.macro),
            .macroReference: Theme.color(theme.dark ? "65E0D1" : "005B54"),
            .dataset: Theme.color(theme.dark ? "60DAD2" : "006660"), .column: Theme.color(theme.dark ? "C1A5FF" : "6A368B")
        ]
        for span in analysis.spans {
            if let color = colors[span.role] { layout.addTemporaryAttribute(.foregroundColor, value: color, forCharacterRange: span.range) }
        }
    }

    func textDidChange(_ notification: Notification) {
        editor.rebuildLineStarts()
        queueAnalysis()
        updateLocation()
    }

    func undoManager(for view: NSTextView) -> UndoManager? { sasDocument?.undoManager }

    func textViewDidChangeSelection(_ notification: Notification) { updateLocation() }

    func textView(_ textView: NSTextView, completions words: [String], forPartialWordRange range: NSRange,
                  indexOfSelectedItem index: UnsafeMutablePointer<Int>?) -> [String] {
        index?.pointee = 0
        let partial = (source as NSString).substring(with: range).lowercased()
        let candidates = Set(Analysis.keywords.map { $0.uppercased() } + analysis.macros)
        return candidates.filter { $0.lowercased().hasPrefix(partial) }.sorted()
    }

    @objc private func redrawGutter() { gutter.needsDisplay = true }

    private func updateLocation() {
        let caret = editor.selectedRange().location
        guard caret != NSNotFound else { return }
        let line = editor.lineIndex(at: caret)
        let column = (source as NSString).substring(with: NSRange(location: editor.lineStarts[line],
                                                                   length: caret - editor.lineStarts[line])).count + 1
        location.stringValue = "Ln \(line + 1)   Col \(column)"
        editor.needsDisplay = true
        redrawGutter()
        if mode == .outline && analysisRevision == revision {
            var match: Section?
            var next = analysis.sections
            while let node = next.last(where: { NSLocationInRange(caret, $0.range) ||
                (caret == (source as NSString).length && caret == NSMaxRange($0.range)) }) {
                match = node
                next = node.children
            }
            if match !== currentSection {
                currentSection = match
                outline.enumerateAvailableRowViews { row, index in
                    row.needsDisplay = true
                    if let cell = self.outline.view(atColumn: 0, row: index, makeIfNecessary: false) as? NSTableCellView {
                        cell.imageView?.image = self.marker(for: self.outline.item(atRow: index) as? Section)
                    }
                }
            }
        }
    }

    @objc private func changeNavigator() {
        search.placeholderString = ["Filter outline", "Filter structure", "Filter diagnostics"][navigator.selectedSegment]
        refreshOutline()
    }

    func controlTextDidChange(_ notification: Notification) { refreshOutline() }

    private func refreshOutline() {
        updatingOutline = true
        let query = search.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        visibleChildren.removeAll(keepingCapacity: true)
        func filter(_ items: [Section], include: Bool = false) -> [Section] {
            items.filter { item in
                let matches = include || query.isEmpty || item.title.localizedCaseInsensitiveContains(query)
                let children = filter(item.children, include: matches)
                visibleChildren[ObjectIdentifier(item)] = children
                return matches || !children.isEmpty
            }
        }
        roots = filter([analysis.sections, analysis.structure, analysis.diagnostics][mode.rawValue])
        empty.stringValue = query.isEmpty
            ? ["Add a heading with /* # Title */", "No DATA, PROC, or macro blocks", "No structural diagnostics"][mode.rawValue]
            : "No matching results"
        empty.isHidden = !roots.isEmpty
        let earlierSelection = outline.item(atRow: outline.selectedRow) as? Section
        outline.reloadData()
        func expand(_ items: [Section]) {
            for node in items where !node.children.isEmpty {
                if !query.isEmpty || !collapsed.contains(nodePath(node)) {
                    outline.expandItem(node)
                    expand(visibleChildren[ObjectIdentifier(node)] ?? [])
                }
            }
        }
        expand(roots)
        if let earlierSelection {
            let row = outline.row(forItem: earlierSelection)
            if row >= 0 { outline.selectRowIndexes(IndexSet(integer: row), byExtendingSelection: false) }
        }
        updatingOutline = false
        updateLocation()
    }

    private func nodePath(_ node: Section) -> String {
        let siblings = node.parent?.children ?? [analysis.sections, analysis.structure, analysis.diagnostics][mode.rawValue]
        let occurrence = siblings.prefix { $0 !== node }.filter { $0.title == node.title }.count
        return (node.parent.map(nodePath) ?? String(mode.rawValue)) + "/\(node.title.count):\(node.title):\(occurrence)"
    }

    func outlineViewItemDidExpand(_ notification: Notification) {
        if !updatingOutline, search.stringValue.isEmpty, let item = notification.userInfo?["NSObject"] as? Section {
            collapsed.remove(nodePath(item))
        }
    }

    func outlineViewItemDidCollapse(_ notification: Notification) {
        if !updatingOutline, search.stringValue.isEmpty, let item = notification.userInfo?["NSObject"] as? Section {
            collapsed.insert(nodePath(item))
        }
    }

    private func children(_ item: Any?) -> [Section] {
        guard let node = item as? Section else { return roots }
        return visibleChildren[ObjectIdentifier(node)] ?? []
    }

    func outlineView(_ outlineView: NSOutlineView, numberOfChildrenOfItem item: Any?) -> Int { children(item).count }
    func outlineView(_ outlineView: NSOutlineView, child index: Int, ofItem item: Any?) -> Any { children(item)[index] }
    func outlineView(_ outlineView: NSOutlineView, isItemExpandable item: Any) -> Bool { !children(item).isEmpty }

    private func marker(for node: Section?) -> NSImage? {
        guard let node else { return nil }
        let symbol = node === currentSection && mode == .outline ? "circle.fill" : mode == .diagnostics ? "exclamationmark.circle" : nil
        return symbol.flatMap { NSImage(systemSymbolName: $0, accessibilityDescription: nil) }
    }

    func outlineView(_ outlineView: NSOutlineView, viewFor tableColumn: NSTableColumn?, item: Any) -> NSView? {
        guard let node = item as? Section else { return nil }
        let cell = NSTableCellView()
        let label = NSTextField(labelWithString: node.title)
        let line = NSTextField(labelWithString: String(node.line + 1))
        let dot = NSImageView()
        dot.image = marker(for: node)
        dot.contentTintColor = theme.color(\.accent)
        cell.imageView = dot
        let markerColors = [theme.text, "B92D46", theme.string, theme.number, theme.macro, theme.function]
        label.textColor = node.marker > 0 ? Theme.color(node.marker == 1 && theme.dark ? "FF9DA9" : markerColors[node.marker]) : theme.color(\.text)
        label.lineBreakMode = .byTruncatingTail
        label.font = .systemFont(ofSize: mode == .outline ? 15 : 12, weight: node.level == 1 ? .semibold : .regular)
        line.font = .monospacedDigitSystemFont(ofSize: 10, weight: .medium)
        line.textColor = theme.color(\.muted)
        line.setContentCompressionResistancePriority(.required, for: .horizontal)
        cell.textField = label
        cell.toolTip = node.title
        for view in [dot, label, line] as [NSView] {
            view.translatesAutoresizingMaskIntoConstraints = false
            cell.addSubview(view)
        }
        NSLayoutConstraint.activate([
            dot.leadingAnchor.constraint(equalTo: cell.leadingAnchor, constant: 2),
            dot.centerYAnchor.constraint(equalTo: cell.centerYAnchor),
            dot.widthAnchor.constraint(equalToConstant: 11),
            dot.heightAnchor.constraint(equalToConstant: 11),
            label.leadingAnchor.constraint(equalTo: dot.trailingAnchor, constant: 4),
            label.centerYAnchor.constraint(equalTo: cell.centerYAnchor),
            line.leadingAnchor.constraint(greaterThanOrEqualTo: label.trailingAnchor, constant: 6),
            line.trailingAnchor.constraint(equalTo: cell.trailingAnchor, constant: -4),
            line.centerYAnchor.constraint(equalTo: cell.centerYAnchor)
        ])
        return cell
    }

    func outlineViewSelectionDidChange(_ notification: Notification) {
        guard !updatingOutline, analysisRevision == revision,
              let node = outline.item(atRow: outline.selectedRow) as? Section,
              editor.lineStarts.indices.contains(node.line) else { return }
        let target = mode == .outline ? NSRange(location: editor.lineStarts[node.line], length: 0) : node.range
        editor.setSelectedRange(target)
        editor.scrollRangeToVisible(target)
    }

    @objc private func copySection(_ sender: Any?) {
        guard mode == .outline, analysisRevision == revision,
              let section = outline.item(atRow: outline.clickedRow) as? Section else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString((source as NSString).substring(with: section.range), forType: .string)
    }

    func outlineView(_ outlineView: NSOutlineView, pasteboardWriterForItem item: Any) -> NSPasteboardWriting? {
        guard mode == .outline, search.stringValue.isEmpty, analysisRevision == revision,
              let section = item as? Section, section.index != nil else { return nil }
        draggedSection = section
        let payload = NSPasteboardItem()
        payload.setString(String(revision), forType: dragType)
        return payload
    }

    private func dropTarget(_ info: NSDraggingInfo, item: Any?, childIndex: Int) -> (Section, Int32)? {
        guard mode == .outline, search.stringValue.isEmpty, analysisRevision == revision,
              info.draggingSource as? NSOutlineView === outline,
              info.draggingPasteboard.string(forType: dragType) == String(revision),
              let draggedSection else { return nil }
        let target: Section
        let placement: Int32
        if childIndex == NSOutlineViewDropOnItemIndex {
            guard let candidate = item as? Section, candidate.hashHeading, draggedSection.hashHeading else { return nil }
            target = candidate
            placement = Int32(SAS_OUTLINE_INTO)
        } else {
            let siblings = children(item)
            guard childIndex >= 0, !siblings.isEmpty, childIndex <= siblings.count else { return nil }
            target = siblings[min(childIndex, siblings.count - 1)]
            placement = Int32(childIndex == siblings.count ? SAS_OUTLINE_AFTER : SAS_OUTLINE_BEFORE)
        }
        var ancestor: Section? = target
        while let node = ancestor {
            if node === draggedSection { return nil }
            ancestor = node.parent
        }
        return (target, placement)
    }

    func outlineView(_ outlineView: NSOutlineView, validateDrop info: NSDraggingInfo, proposedItem item: Any?,
                     proposedChildIndex index: Int) -> NSDragOperation {
        dropTarget(info, item: item, childIndex: index) == nil ? [] : .move
    }

    func outlineView(_ outlineView: NSOutlineView, acceptDrop info: NSDraggingInfo, item: Any?, childIndex index: Int) -> Bool {
        guard let (target, placement) = dropTarget(info, item: item, childIndex: index),
              let from = draggedSection?.index, let to = target.index else { return false }
        let snapshot = source
        let utf8 = Array(snapshot.utf8)
        var options = SASOutlineOptions(section_min_equals: 4, subsection_min_stars: 4)
        var replacement: UnsafeMutablePointer<CChar>?
        var start = 0
        var end = 0
        var caret = 0
        let moved = snapshot.withCString {
            sas_outline_move($0, utf8.count, &options, from, to, placement, &replacement, &start, &end, &caret)
        }
        defer { free(replacement) }
        guard moved != 0, let replacement else { return false }
        let location = String(decoding: utf8[..<start], as: UTF8.self).utf16.count
        let length = String(decoding: utf8[start..<end], as: UTF8.self).utf16.count
        let selection = NSRange(location: location, length: length)
        let code = String(cString: replacement)
        replace(selection, with: code)
        let updated = Array(source.utf8)
        if caret <= updated.count {
            let newCaret = String(decoding: updated[..<caret], as: UTF8.self).utf16.count
            editor.setSelectedRange(NSRange(location: newCaret, length: 0))
            editor.scrollRangeToVisible(editor.selectedRange())
        }
        return true
    }

    func outlineView(_ outlineView: NSOutlineView, draggingSession session: NSDraggingSession,
                     endedAt screenPoint: NSPoint, operation: NSDragOperation) {
        draggedSection = nil
    }

    @objc private func focusEditor() { window?.makeFirstResponder(editor) }

    @objc func toggleOutline(_ sender: Any?) { split.splitViewItems.first?.isCollapsed.toggle() }
    @objc func filterOutline(_ sender: Any?) {
        split.splitViewItems.first?.isCollapsed = false
        window?.makeFirstResponder(search)
    }
    @objc func expandAll(_ sender: Any?) { outline.expandItem(nil, expandChildren: true) }
    @objc func collapseAll(_ sender: Any?) { outline.collapseItem(nil, collapseChildren: true) }

    @objc func toggleComment(_ sender: Any?) {
        let text = source as NSString
        let selected = editor.selectedRange()
        var range = selected.length == 0 ? text.lineRange(for: selected) : selected
        if selected.length == 0 {
            while range.length > 0 && [10, 13].contains(text.character(at: NSMaxRange(range) - 1)) { range.length -= 1 }
        }
        guard range.length > 0 else { return }
        let start = text.substring(to: range.location).utf8.count
        let end = start + text.substring(with: range).utf8.count
        var bytes: UnsafeMutablePointer<CChar>?
        var size = 0
        let result = source.withCString { sas_comment_toggle($0, source.utf8.count, start, end, &bytes, &size) }
        defer { free(bytes) }
        guard result > 0, let bytes else { NSSound.beep(); return }
        let replacement = String(decoding: UnsafeRawBufferPointer(start: bytes, count: size), as: UTF8.self)
        let caret = range.location + min(selected.location - range.location, replacement.utf16.count)
        replace(range, with: replacement)
        if selected.length == 0 { editor.setSelectedRange(NSRange(location: caret, length: 0)) }
    }

    @objc func formatDocument(_ sender: Any?) {
        var document = SaDoc()
        guard source.withCString({ sa_parse($0, source.utf8.count, &document) }) != 0 else { NSSound.beep(); return }
        defer { sa_free(&document) }
        guard let formatted = sa_format(&document, 0, document.length, SaIndent(width: 4, tab_width: 4, use_tabs: 0)) else { NSSound.beep(); return }
        defer { free(formatted) }
        let output = String(cString: formatted)
        guard output != source else { return }
        let caret = min(editor.selectedRange().location, output.utf16.count)
        replace(NSRange(location: 0, length: source.utf16.count), with: output)
        editor.setSelectedRange(NSRange(location: caret, length: 0))
    }

    private func replace(_ range: NSRange, with replacement: String) {
        guard editor.shouldChangeText(in: range, replacementString: replacement) else { return }
        editor.replaceCharacters(in: range, with: replacement)
        editor.didChangeText()
        editor.setSelectedRange(NSRange(location: range.location, length: replacement.utf16.count))
    }

    @objc private func chooseTheme(_ sender: NSMenuItem) {
        guard let id = sender.representedObject as? String else { return }
        UserDefaults.standard.set(id, forKey: "editorTheme")
        NotificationCenter.default.post(name: Self.themeChanged, object: nil)
    }

    static func appearanceMenu(target: AnyObject? = nil) -> NSMenu {
        let menu = NSMenu(title: "Appearance")
        for theme in Theme.all {
            let entry = menu.addItem(withTitle: theme.name, action: #selector(chooseTheme(_:)), keyEquivalent: "")
            entry.target = target
            entry.representedObject = theme.id
            entry.state = theme.id == Theme.current.id ? .on : .off
        }
        return menu
    }

    @objc func validateMenuItem(_ item: NSMenuItem) -> Bool {
        if item.action == #selector(copySection(_:)) {
            return mode == .outline && analysisRevision == revision && outline.clickedRow >= 0
        }
        if item.action == #selector(chooseTheme(_:)) {
            item.state = (item.representedObject as? String) == Theme.current.id ? .on : .off
        }
        return true
    }

    func toolbarAllowedItemIdentifiers(_ toolbar: NSToolbar) -> [NSToolbarItem.Identifier] {
        [.navigator, .flexibleSpace, .appearance, .search]
    }

    func toolbarDefaultItemIdentifiers(_ toolbar: NSToolbar) -> [NSToolbarItem.Identifier] {
        [.navigator, .flexibleSpace, .search, .appearance]
    }

    func toolbar(_ toolbar: NSToolbar, itemForItemIdentifier id: NSToolbarItem.Identifier,
                 willBeInsertedIntoToolbar flag: Bool) -> NSToolbarItem? {
        if id == .appearance {
            let item = NSMenuToolbarItem(itemIdentifier: id)
            item.label = "Appearance"
            item.toolTip = "Choose an editor theme"
            item.image = NSImage(systemSymbolName: "circle.lefthalf.filled", accessibilityDescription: "Appearance")
            item.menu = Self.appearanceMenu(target: self)
            return item
        }
        guard id == .search || id == .navigator else { return nil }
        let item = NSToolbarItem(itemIdentifier: id)
        item.target = self
        if id == .search {
            item.label = "Filter Outline"
            item.image = NSImage(systemSymbolName: "magnifyingglass", accessibilityDescription: item.label)
            item.action = #selector(filterOutline(_:))
        } else {
            item.label = "Toggle Outline"
            item.image = NSImage(systemSymbolName: "sidebar.left", accessibilityDescription: item.label)
            item.action = #selector(toggleOutline(_:))
        }
        item.toolTip = item.label
        return item
    }
}

private extension NSToolbarItem.Identifier {
    static let navigator = Self("Navigator")
    static let appearance = Self("Appearance")
    static let search = Self("FilterOutline")
}
