import QtQuick
import QtQuick.Controls

// A small toggle or menu opener for the composer's bar. `dot` shows an on/off
// square, `chevron` marks one that opens a list. `active` is the checked state:
// the accent, faintly.
Button {
    id: root
    property bool active: false
    property bool dot: false
    property bool chevron: false
    // For one that opens a list: whether the list is open now. The arrow
    // points sideways while it is closed and down once it is open.
    property bool expanded: false
    // An optional pixel icon before the text, drawn in `iconColor`.
    property var iconRows: []
    property color iconColor: theme.foreground

    implicitHeight: 28
    leftPadding: 10
    rightPadding: 10
    topPadding: 0
    bottomPadding: 0
    font.pixelSize: theme.textSize
    font.weight: Font.Medium
    scale: root.down ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: root.active ? theme.tint(theme.accent, root.hovered ? 0.3 : 0.22)
             : theme.tint(theme.foreground, root.hovered ? 0.08 : 0)
        border.color: root.visualFocus ? (theme.colors.bright_foreground || theme.foreground)
                    : root.active ? theme.tint(theme.accent, 0.7) : theme.tint(theme.foreground, 0.2)
        opacity: root.enabled ? 1 : 0.5
        Behavior on color { ColorAnimation { duration: 150 } }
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
        PixelIcon {
            visible: root.iconRows.length > 0
            anchors.verticalCenter: parent.verticalCenter
            pixel: 1
            rows: root.iconRows
            color: root.iconColor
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
            rows: root.expanded ? ["#...#", ".#.#.", "..#.."]
                                : ["#..", ".#.", "..#", ".#.", "#.."]
            color: Qt.alpha(theme.foreground, 0.7)
        }
    }
}
