import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The left column, as in Omarchy's own apps: the way to start a conversation,
// the earlier ones to go back to, and the settings at the foot.
Rectangle {
    id: root
    // Which page the window shows: 0 is a conversation, 1 the settings.
    property int page: 0
    signal newConversation()
    signal conversationOpened()
    signal settingsOpened()
    signal hideRequested()

    color: theme.tint(theme.foreground, 0.04)

    function renameCurrent() {
        for (let i = 0; i < list.count; ++i) {
            const row = list.itemAtIndex(i)
            if (row && row.selected) { row.edit(); return }
        }
    }

    // The line between the sidebar and the window.
    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: theme.tint(theme.foreground, 0.12)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        anchors.rightMargin: 11
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            AppMark {
                Layout.leftMargin: 6
                Layout.alignment: Qt.AlignVCenter
                pixel: 2
                Accessible.name: qsTr("Omavibe")
                HoverHandler { id: markHover }
                ToolTip.visible: markHover.hovered
                ToolTip.text: qsTr("Omavibe")
                ToolTip.delay: 600
            }
            Item { Layout.fillWidth: true }
            IconButton {
                objectName: "sidebarHide"
                rows: ["#########", "#.#.....#", "#.#.....#", "#.#.....#", "#.#.....#", "#########"]
                color: Qt.alpha(theme.foreground, 0.6)
                margin: 6
                Accessible.name: qsTr("Hide the sidebar")
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Hide the sidebar (Ctrl+B)")
                ToolTip.delay: 600
                onClicked: root.hideRequested()
            }
        }

        ActionButton {
            objectName: "newConversation"
            Layout.fillWidth: true
            Layout.topMargin: 4
            text: qsTr("New conversation")
            enabled: !backend.busy
            onClicked: root.newConversation()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Start a new conversation (Ctrl+N)")
            ToolTip.delay: 600
        }

        Label {
            Layout.topMargin: 10
            Layout.leftMargin: 4
            text: qsTr("Conversations")
            font.family: theme.monoFamily
            font.weight: Font.DemiBold
            font.pixelSize: theme.textSize - 1
            color: Qt.alpha(theme.foreground, 0.55)
        }

        ListView {
            id: list
            objectName: "sessionList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            model: backend.sessions
            ScrollBar.vertical: ScrollBar {}
            delegate: SessionRow {
                required property var modelData
                width: ListView.view.width
                title: modelData.title
                selected: root.page === 0 && backend.sessionId === modelData.id
                enabled: !backend.busy
                onOpened: { backend.openSession(modelData.id); root.conversationOpened() }
                onRenamed: newTitle => backend.renameSession(modelData.id, newTitle)
                onRemoved: backend.deleteSession(modelData.id)
            }

            // An empty list says what it will hold.
            Label {
                anchors.fill: parent
                anchors.margins: 4
                visible: list.count === 0
                text: qsTr("Your conversations will be here")
                wrapMode: Text.Wrap
                color: Qt.alpha(theme.foreground, 0.55)
                font.pixelSize: theme.textSize - 1
            }
        }

        // Settings is a place in the sidebar, not a window of its own.
        Rectangle {
            id: settingsItem
            objectName: "settingsNav"
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: Math.min(4, theme.radius)
            color: root.page === 1 ? theme.tint(theme.foreground, 0.12)
                 : navHover.hovered ? theme.tint(theme.foreground, 0.08) : "transparent"
            Behavior on color { ColorAnimation { duration: 150 } }
            HoverHandler { id: navHover }
            TapHandler { onTapped: root.settingsOpened() }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 10
                spacing: 10
                PixelIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    pixel: 1
                    color: root.page === 1 || navHover.hovered ? theme.foreground : Qt.alpha(theme.foreground, 0.72)
                    rows: ["....###....",
                           ".##.###.##.",
                           ".#########.",
                           "..###.###..",
                           "####...####",
                           "###.....###",
                           "####...####",
                           "..###.###..",
                           ".#########.",
                           ".##.###.##.",
                           "....###...."]
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Settings")
                    font.weight: root.page === 1 ? Font.Medium : Font.Normal
                    color: root.page === 1 || navHover.hovered ? theme.foreground : Qt.alpha(theme.foreground, 0.85)
                }
            }
            ToolTip.visible: navHover.hovered
            ToolTip.text: qsTr("Settings (Ctrl+,)")
            ToolTip.delay: 600
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Settings")
        }
    }
}
