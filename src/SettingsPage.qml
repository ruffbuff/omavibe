import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Where the agent works and what it may do: set once, so not on the chat.
Item {
    id: page
    property color surface: theme.background
    property color line: theme.foreground
    property color secondary: theme.foreground
    property color tertiary: theme.foreground
    signal back()

    function focusFolder() { folderField.forceActiveFocus(); folderField.selectAll() }

    ColumnLayout {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 32, 640)
        anchors.topMargin: 8
        spacing: 24

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Settings")
                font.pixelSize: theme.textSize * 1.8
                font.bold: true
            }
            Button {
                text: qsTr("Back to chat")
                flat: true
                Material.roundedScale: theme.radius
                onClicked: page.back()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Workspace"); font.bold: true }
            Label {
                Layout.fillWidth: true
                text: qsTr("The folder the agent works in. A new app or web app is created inside it.")
                color: page.secondary
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                TextField {
                    id: folderField
                    objectName: "projectField"
                    Layout.fillWidth: true
                    text: backend.projectPath
                    selectByMouse: true
                    Accessible.name: qsTr("Workspace")
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 8
                    bottomPadding: 8
                    background: Rectangle {
                        radius: theme.radius
                        color: page.surface
                        border.color: folderField.activeFocus ? theme.accent : page.line
                    }
                    onAccepted: backend.projectPath = text
                    onEditingFinished: backend.projectPath = text
                }
                OutlineButton {
                    text: qsTr("Choose folder…")
                    enabled: !backend.busy
                    onClicked: backend.chooseFolder()
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Permissions"); font.bold: true }
            Switch {
                id: editSwitch
                objectName: "editSwitch"
                text: qsTr("Can edit files")
                checked: backend.canEdit
                enabled: !backend.busy
                onToggled: backend.canEdit = checked
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Off, the agent only reads and answers. On, it writes files in the workspace and runs build commands: scaffolding, cmake, tests, git.")
                color: page.secondary
                wrapMode: Text.Wrap
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Label { text: qsTr("Agent"); font.bold: true }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    Layout.fillWidth: true
                    text: backend.agentAvailable ? qsTr("%1 connected").arg(backend.agent) : backend.status
                    color: page.secondary
                    wrapMode: Text.Wrap
                }
                OutlineButton {
                    text: qsTr("Check again")
                    onClicked: backend.refreshAgent()
                }
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Omachat uses the agent chosen in the Omarchy Agents panel.")
                color: page.tertiary
                wrapMode: Text.Wrap
            }
        }
    }
}
