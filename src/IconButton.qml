import QtQuick
import QtQuick.Controls

// A button that is only an icon: no box, so hovering it lights a circle that
// fits the icon rather than a square around it. The icon is the content.
Button {
    id: control

    implicitWidth: 32
    implicitHeight: 32
    padding: 0
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    background: Rectangle {
        radius: width / 2
        color: control.down ? theme.tint(theme.foreground, 0.14)
             : control.hovered ? theme.tint(theme.foreground, 0.08) : "transparent"
        border.color: control.visualFocus ? (theme.colors.bright_foreground || theme.foreground) : "transparent"
    }
}
