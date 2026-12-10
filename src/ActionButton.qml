import QtQuick
import QtQuick.Controls

// A button in Omarchy's own style: a faint fill that lifts on hover and press,
// a quiet border, the theme's corners, and a brighter border on focus. The
// main action of a row is `primary`: filled with the accent.
Button {
    id: control

    property bool primary: false
    // 32 on its own; 28 in a bar of chips, so they all stand on one line.
    property int controlHeight: 32

    leftPadding: 14
    rightPadding: 14
    topPadding: 6
    bottomPadding: 6
    font.pixelSize: theme.textSize
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    contentItem: Label {
        text: control.text
        font.pixelSize: control.font.pixelSize
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        // The accent can be light or dark: its own readable color goes on it.
        color: control.primary && control.enabled ? theme.accentForeground
             : control.enabled ? theme.foreground : Qt.alpha(theme.foreground, 0.4)
        font.weight: Font.Medium
    }

    // omarchy.org's buttons: the accent filled for the main action, lightening
    // on hover; the rest transparent with a strong border that fills on hover.
    // Pressing shrinks a button a little, and changes take 150 ms.
    scale: control.down ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    background: Rectangle {
        implicitWidth: 72
        implicitHeight: control.controlHeight
        radius: Math.min(4, theme.radius)
        color: control.primary && control.enabled
            ? Qt.lighter(theme.accent, control.hovered ? 1.14 : 1)
            : theme.tint(theme.foreground, control.enabled && control.hovered ? 0.08 : 0)
        Behavior on color { ColorAnimation { duration: 150 } }
        border.color: control.visualFocus ? (theme.colors.bright_foreground || theme.foreground)
            : control.primary && control.enabled ? "transparent"
            : theme.tint(theme.foreground, control.enabled ? 0.2 : 0.1)
    }
}
