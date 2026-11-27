import AppKit

final class CodeView: NSTextView {
    var activeLineColor = NSColor.clear
    var lineStarts = [0]

    func rebuildLineStarts() {
        let text = string as NSString
        var starts = [0]
        var index = 0
        while index < text.length {
            let character = text.character(at: index)
            index += 1
            if character == 13 {
                if index < text.length && text.character(at: index) == 10 { index += 1 }
                starts.append(index)
            } else if character == 10 {
                starts.append(index)
            }
        }
        lineStarts = starts
    }

    func lineIndex(at position: Int) -> Int {
        var low = 0
        var high = lineStarts.count
        while low + 1 < high {
            let middle = (low + high) / 2
            if lineStarts[middle] <= position { low = middle } else { high = middle }
        }
        return low
    }

    func lineRect(at position: Int) -> NSRect? {
        guard let layoutManager, let textContainer else { return nil }
        layoutManager.ensureLayout(for: textContainer)
        if position == (string as NSString).length,
           layoutManager.extraLineFragmentTextContainer === textContainer {
            return layoutManager.extraLineFragmentRect.offsetBy(dx: textContainerOrigin.x, dy: textContainerOrigin.y)
        }
        guard layoutManager.numberOfGlyphs > 0 else { return nil }
        let glyph = min(layoutManager.numberOfGlyphs - 1, layoutManager.glyphIndexForCharacter(at: position))
        return layoutManager.lineFragmentRect(forGlyphAt: glyph, effectiveRange: nil).offsetBy(dx: textContainerOrigin.x, dy: textContainerOrigin.y)
    }

    override func drawBackground(in rect: NSRect) {
        super.drawBackground(in: rect)
        guard let line = lineRect(at: selectedRange().location) else { return }
        activeLineColor.setFill()
        NSRect(x: rect.minX, y: line.minY, width: rect.width, height: line.height).intersection(rect).fill()
    }

    override var rangeForUserCompletion: NSRange {
        let range = super.rangeForUserCompletion
        guard range.location != NSNotFound, range.location > 0 else { return range }
        let before = (string as NSString).character(at: range.location - 1)
        return before == 37 || before == 38 ? NSRange(location: range.location - 1, length: range.length + 1) : range
    }
}

final class LineNumbers: NSRulerView {
    var theme = Theme.current

    override func drawHashMarksAndLabels(in rect: NSRect) {
        theme.color(\.sidebar).setFill()
        bounds.fill()
        theme.color(\.border).setFill()
        NSRect(x: bounds.maxX - 1, y: bounds.minY, width: 1, height: bounds.height).fill()

        guard let text = clientView as? CodeView, let layout = text.layoutManager,
              let container = text.textContainer else { return }
        let visible = text.visibleRect
        let origin = text.textContainerOrigin
        let glyphs = layout.glyphRange(forBoundingRect: visible.offsetBy(dx: -origin.x, dy: -origin.y), in: container)
        let font = NSFont.monospacedDigitSystemFont(ofSize: 11, weight: .medium)
        let current = text.lineIndex(at: text.selectedRange().location)
        var last = -1
        func drawNumber(_ line: Int, at y: CGFloat, height: CGFloat) {
            let label = NSAttributedString(string: String(line + 1), attributes: [
                .font: font, .foregroundColor: theme.color(line == current ? \.accent : \.muted)
            ])
            let size = label.size()
            let point = convert(NSPoint(x: 0, y: y), from: text)
            label.draw(at: NSPoint(x: bounds.maxX - size.width - 9, y: point.y + (height - size.height) / 2))
        }
        layout.enumerateLineFragments(forGlyphRange: glyphs) { bounds, _, _, range, _ in
            let line = text.lineIndex(at: layout.characterIndexForGlyph(at: range.location))
            if line != last {
                drawNumber(line, at: origin.y + bounds.minY, height: bounds.height)
                last = line
            }
        }
        if layout.extraLineFragmentTextContainer === container,
           let final = text.lineStarts.last, final == (text.string as NSString).length {
            let line = layout.extraLineFragmentRect
            drawNumber(text.lineStarts.count - 1, at: origin.y + line.minY, height: line.height)
        }
    }
}
