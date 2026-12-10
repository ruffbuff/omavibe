import QtQuick
import QtQuick.Controls

// A button with no chrome until it is hovered: for the actions that should sit
// quietly in a corner or a bar (the settings gear, Clear).
Button {
    id: control

    leftPadding: 10
    rightPadding: 10
    topPadding: 5
    bottomPadding: 5
    font.pixelSize: theme.textSize
    scale: control.down ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    contentItem: Label {
        text: control.text
        font: control.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        color: control.enabled ? Qt.alpha(theme.foreground, control.hovered ? 1 : 0.8)
                               : Qt.alpha(theme.foreground, 0.4)
    }

    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: control.hovered ? theme.tint(theme.foreground, 0.08) : "transparent"
        Behavior on color { ColorAnimation { duration: 150 } }
        border.color: control.visualFocus ? (theme.colors.bright_foreground || theme.foreground) : "transparent"
    }
}
