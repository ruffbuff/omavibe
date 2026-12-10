import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A fenced block of code: monospace on its own surface, with a Copy button.
Rectangle {
    id: root
    property string code: ""
    property string language: ""
    property int pixelSize: 12
    property color surface: theme.background
    property color line: theme.foreground

    implicitHeight: codeText.implicitHeight + 24
    radius: Math.min(4, theme.radius)
    color: surface
    border.color: line

    TextEdit {
        id: codeText
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        anchors.rightMargin: 64
        text: root.code
        readOnly: true
        selectByMouse: true
        wrapMode: TextEdit.WrapAnywhere
        textFormat: TextEdit.PlainText
        color: theme.foreground
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        font.family: "monospace"
        font.pixelSize: root.pixelSize - 1
    }

    Button {
        id: copyButton
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 4
        flat: true
        implicitHeight: 28
        text: copied.running ? qsTr("Copied") : qsTr("Copy")
        font.pixelSize: root.pixelSize - 1
        Material.roundedScale: theme.radius
        onClicked: {
            codeText.selectAll()
            codeText.copy()
            codeText.deselect()
            copied.restart()
        }
        Timer { id: copied; interval: 1500 }
    }
}
