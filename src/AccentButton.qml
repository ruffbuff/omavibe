import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// The one main action of a row: filled with the accent, in a caption that
// reads on it. Material's own highlighted button ignores Material.foreground
// and its fill is unreliable under a custom window color, so both are ours.
Button {
    id: root
    property color idle: theme.foreground

    implicitHeight: 32
    topInset: 0
    bottomInset: 0
    Material.roundedScale: theme.radius
    background: Rectangle {
        radius: theme.radius
        color: root.enabled ? theme.accent : root.idle
        opacity: root.down ? 0.8 : 1
        border.color: root.visualFocus ? theme.foreground : "transparent"
    }
    contentItem: Label {
        text: root.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        font.bold: true
        elide: Text.ElideRight
        color: root.enabled ? theme.accentForeground : Qt.alpha(theme.foreground, 0.55)
    }
}
