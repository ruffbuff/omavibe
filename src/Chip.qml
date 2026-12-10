import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A small toggle or menu opener for the composer's bar. `dot` shows an
// on/off square, `chevron` marks one that opens a list.
Button {
    id: root
    property bool active: false
    property bool dot: false
    property bool chevron: false
    property color line: theme.colors.selection || theme.foreground

    flat: true
    implicitHeight: 28
    leftPadding: 10
    rightPadding: 10
    topInset: 0
    bottomInset: 0
    Material.roundedScale: theme.radius
    font.pixelSize: theme.textSize

    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: root.active ? Qt.alpha(theme.accent, 0.16) : root.hovered ? root.line : "transparent"
        border.color: root.active || root.visualFocus ? theme.accent : root.line
        opacity: root.enabled ? 1 : 0.5
    }
    contentItem: Row {
        spacing: 7
        opacity: root.enabled ? 1 : 0.5
        // The square is filled when it is on, an outline when it is off.
        Rectangle {
            visible: root.dot
            anchors.verticalCenter: parent.verticalCenter
            width: 8
            height: 8
            color: root.active ? theme.accent : "transparent"
            border.color: root.active ? theme.accent : Qt.alpha(theme.foreground, 0.55)
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font: root.font
            color: theme.foreground
            elide: Text.ElideRight
        }
        PixelIcon {
            visible: root.chevron
            anchors.verticalCenter: parent.verticalCenter
            pixel: 2
            rows: ["#...#", ".#.#.", "..#.."]
            color: Qt.alpha(theme.foreground, 0.7)
        }
    }
}
