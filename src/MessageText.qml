import QtQuick
import QtQuick.Controls

// One piece of an agent's answer: Markdown with room between paragraphs.
TextEdit {
    id: root
    property int pixelSize: 12
    property bool markdownText: true

    readOnly: true
    selectByMouse: true
    wrapMode: TextEdit.Wrap
    textFormat: markdownText ? TextEdit.MarkdownText : TextEdit.PlainText
    color: theme.foreground
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground
    font.pixelSize: pixelSize
    onLinkActivated: link => Qt.openUrlExternally(link)

    // Qt's Markdown import sets no spacing, so it is added once the text is in.
    // Changing a block's format reports the text as changed, so it is guarded.
    property bool polishing: false
    function polish() {
        if (!markdownText || polishing)
            return
        polishing = true
        markdown.polish(root.textDocument, pixelSize)
        polishing = false
    }
    // Applied as soon as the text is in, so the first frame is already spaced.
    onTextChanged: polish()
    onPixelSizeChanged: polish()
    Component.onCompleted: polish()
}
