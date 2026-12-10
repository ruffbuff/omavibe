import QtQuick
import QtQuick.Controls

// A fenced block of code: monospace on a faint surface, with a Copy button
// that appears quietly in the corner.
Rectangle {
    id: root
    property string code: ""
    property string language: ""
    property int pixelSize: 12

    implicitHeight: codeText.implicitHeight + 24
    radius: Math.min(4, theme.radius)
    color: theme.tint(theme.foreground, 0.05)
    border.color: theme.tint(theme.foreground, 0.14)

    TextEdit {
        id: codeText
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        anchors.rightMargin: 68
        text: root.code
        readOnly: true
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        textFormat: TextEdit.PlainText
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        font.family: theme.monoFamily
        font.pixelSize: root.pixelSize - 1
    }

    QuietButton {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 4
        topPadding: 3
        bottomPadding: 3
        text: copied.running ? qsTr("Copied") : qsTr("Copy")
        font.pixelSize: root.pixelSize - 1
        onClicked: {
            codeText.selectAll()
            codeText.copy()
            codeText.deselect()
            copied.restart()
        }
        Timer { id: copied; interval: 1500 }
    }
}
