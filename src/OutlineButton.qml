import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A secondary action: an outline, so it reads as a button on any theme.
Button {
    id: root
    property color line: theme.colors.selection || theme.foreground

    flat: true
    Material.roundedScale: theme.radius
    background: Rectangle {
        radius: theme.radius
        color: root.hovered || root.visualFocus ? root.line : "transparent"
        border.color: root.visualFocus ? theme.accent : root.line
        opacity: root.enabled ? 1 : 0.5
    }
}
