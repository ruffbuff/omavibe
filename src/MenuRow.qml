import QtQuick
import QtQuick.Controls

// One line of a menu: filled on hover, with a square marking the one in use.
Item {
    id: root
    property string text
    property bool marked: false
    signal chosen()

    implicitHeight: 28
    HoverHandler { id: hover }
    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: hover.hovered ? theme.tint(theme.foreground, 0.08) : "transparent"
    }
    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        width: 8
        height: 8
        color: root.marked ? theme.accent : "transparent"
        border.color: root.marked ? theme.accent : "transparent"
    }
    Label {
        anchors.left: parent.left
        anchors.leftMargin: 26
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        elide: Text.ElideRight
        font.weight: root.marked ? Font.Medium : Font.Normal
    }
    TapHandler { onTapped: root.chosen() }
    Accessible.role: Accessible.MenuItem
    Accessible.name: root.text
}
