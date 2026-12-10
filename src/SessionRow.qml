import QtQuick
import QtQuick.Controls

// One conversation in the sidebar: its name, filled when it is the one open.
// On hover it offers to rename it (also F2 or a double click) and to delete it.
Item {
    id: root
    property string title
    property bool selected: false
    signal opened()
    signal renamed(string title)
    signal removed()

    implicitHeight: 32
    readonly property bool hot: hover.hovered || open.visualFocus
    property bool editing: false

    function edit() {
        editing = true
        field.text = title
        field.forceActiveFocus()
        field.selectAll()
    }
    function finish(save) {
        if (!editing)
            return
        editing = false
        if (save && field.text.trim() !== "" && field.text.trim() !== title)
            renamed(field.text.trim())
    }

    HoverHandler { id: hover }

    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: root.selected ? theme.tint(theme.foreground, 0.12)
             : root.hot ? theme.tint(theme.foreground, 0.08) : "transparent"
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
        contentItem: Item {}
        Keys.onReturnPressed: root.opened()
        Keys.onEnterPressed: root.opened()
        Keys.onPressed: event => { if (event.key === Qt.Key_F2) { root.edit(); event.accepted = true } }
        onClicked: root.opened()
        Accessible.name: root.title
        TapHandler { onDoubleTapped: root.edit() }
    }

    // The text sits over the button, which takes the clicks.
    Label {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: root.hot ? 58 : 10
        anchors.verticalCenter: parent.verticalCenter
        visible: !root.editing
        text: root.title
        elide: Text.ElideRight
        color: root.selected || root.hot ? theme.foreground : Qt.alpha(theme.foreground, 0.75)
        font.weight: root.selected ? Font.Medium : Font.Normal
    }

    TextField {
        id: field
        objectName: "renameField"
        anchors.fill: parent
        visible: root.editing
        padding: 0
        leftPadding: 10
        rightPadding: 10
        verticalAlignment: TextInput.AlignVCenter
        selectByMouse: true
        color: theme.foreground
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: theme.background
            border.color: theme.accent
        }
        onAccepted: root.finish(true)
        Keys.onEscapePressed: root.finish(false)
        onActiveFocusChanged: if (!activeFocus) root.finish(true)
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        visible: root.hot && !root.editing
        IconButton {
            objectName: "renameSession"
            margin: 5
            rows: ["....##.", "...####", "..####.", ".####..", "####...", "###....", "#......"]
            Accessible.name: qsTr("Rename this conversation")
            onClicked: root.edit()
        }
        IconButton {
            objectName: "deleteSession"
            margin: 5
            rows: ["#...#", ".#.#.", "..#..", ".#.#.", "#...#"]
            Accessible.name: qsTr("Delete this conversation")
            onClicked: root.removed()
        }
    }
}
