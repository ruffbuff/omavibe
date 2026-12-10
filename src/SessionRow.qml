import QtQuick
import QtQuick.Controls

// One earlier conversation on the start screen: its first message and when it
// was last touched. Clicking opens it; the cross, shown on hover, deletes it.
Item {
    id: root
    property string title
    property string updated
    signal opened()
    signal removed()

    implicitHeight: 30
    readonly property bool hot: hover.hovered || open.visualFocus

    HoverHandler { id: hover }

    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        border.color: theme.tint(theme.foreground, root.hot ? 0.2 : 0.1)
        // Opaque enough that the text reads over the background picture.
        color: root.hot ? theme.tint(theme.foreground, 0.08) : Qt.alpha(theme.background, 0.88)
        Behavior on color { ColorAnimation { duration: 150 } }
    }

    Button {
        id: open
        anchors.fill: parent
        padding: 0
        topInset: 0
        bottomInset: 0
        leftInset: 0
        rightInset: 0
        background: Item {}
        Keys.onReturnPressed: root.opened()
        Keys.onEnterPressed: root.opened()
        onClicked: root.opened()
        Accessible.name: root.title
        contentItem: Item {}
    }

    // The text sits over the button, which takes the clicks.
    Label {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: stamp.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: root.title
        elide: Text.ElideRight
        color: root.hot ? theme.foreground : Qt.alpha(theme.foreground, 0.75)
    }
    Label {
        id: stamp
        anchors.right: parent.right
        anchors.rightMargin: 34
        anchors.verticalCenter: parent.verticalCenter
        visible: !root.hot
        text: { translator.language; return root.updated !== "" ? new Date(root.updated).toLocaleDateString(Qt.locale(), Locale.ShortFormat) : "" }
        color: Qt.alpha(theme.foreground, 0.5)
        font.family: theme.monoFamily
        font.pixelSize: theme.textSize - 1
    }

    // Drawn on top of the row so its click is its own.
    IconButton {
        objectName: "deleteSession"
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        margin: 5
        pixel: 2
        visible: root.hot
        rows: ["#...#", ".#.#.", "..#..", ".#.#.", "#...#"]
        Accessible.name: qsTr("Delete this conversation")
        onClicked: root.removed()
    }
}
